#include "backend.h"

#include <QDir>
#include <QCryptographicHash>
#include <QHash>
#include <QDateTime>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QFile>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QRegularExpression>
#include <QSettings>
#include <QUrl>

namespace {

// A shell command as one short line: codex wraps its commands in `bash -lc "…"`.
QString shortCommand(QString command) {
    const QString wrapper = QStringLiteral("/usr/bin/bash -lc ");
    if (command.startsWith(wrapper)) {
        command.remove(0, wrapper.size());
        if (command.size() >= 2 && (command.startsWith('"') || command.startsWith('\'')) && command.endsWith(command[0]))
            command = command.mid(1, command.size() - 2);
    }
    command = command.section('\n', 0, 0).simplified();
    return command.size() > 72 ? command.left(71) + QChar(0x2026) : command;
}

} // namespace

Backend::Backend(QObject *parent)
    : QObject(parent), m_status(tr("Checking Omarchy agent…")) {
    // Where the agent works is remembered. A new install starts in ~/Work,
    // where Omarchy apps live, rather than wherever the launcher started us.
    const QString saved = QSettings().value("workspace").toString();
    const QString work = QDir::homePath() + "/Work";
    m_zoom = qBound(0.7, QSettings().value("zoom", 1.0).toDouble(), 1.8);
    m_sidebarOpen = QSettings().value("sidebar/open", true).toBool();
    m_sidebarWidth = qBound(180, QSettings().value("sidebar/width", 236).toInt(), 420);
    m_projectPath = QDir(saved).exists() && !saved.isEmpty() ? saved : QDir(work).exists() ? work : QDir::homePath();
    // Streamed text reaches the window at most every 50 ms: it is shown as
    // it comes, but not re-laid out for every few characters.
    m_liveTimer.setSingleShot(true);
    m_liveTimer.setInterval(50);
    connect(&m_liveTimer, &QTimer::timeout, this, &Backend::liveTextChanged);
    loadSessions();
    connect(&m_picker, &FolderPicker::picked, this, &Backend::setProjectPath);
    connect(&m_picker, &FolderPicker::failed, this,
            [this](const QString &) { setStatus(tr("The desktop's folder chooser is not available")); });
    connect(&m_installer, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [this](int code, QProcess::ExitStatus) {
                if (code == 0) {
                    detectArtifact();
                    openArtifact();
                    setStatus(tr("Ready"));
                } else {
                    const QString error = QString::fromLocal8Bit(m_installer.readAllStandardError()).trimmed();
                    setStatus(error.isEmpty() ? tr("The installation failed") : error.split('\n').constLast());
                }
            });
    connect(&m_launcher, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [this](int code, QProcess::ExitStatus) {
                if (code == 0) {
                    detectArtifact();
                    setStatus(tr("%1 is in the app launcher").arg(m_artifact.value("title").toString()));
                } else {
                    const QString error = QString::fromLocal8Bit(m_launcher.readAllStandardError()).trimmed();
                    setStatus(error.isEmpty() ? tr("The installation failed") : error.section('\n', -1));
                }
            });
    connect(&m_process, &QProcess::readyReadStandardOutput, this, &Backend::readOutput);
    connect(&m_process, &QProcess::readyReadStandardError, this, &Backend::readError);
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            setStatus(tr("Could not start %1: %2").arg(agentName(), m_process.errorString()));
    });
    connect(&m_process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this, &Backend::processFinished);
    connect(&m_process, &QProcess::stateChanged, this, [this] { emit busyChanged(); });
    connect(&m_checks, &ProjectChecks::runningChanged, this, [this] { emit busyChanged(); });
    connect(&m_checks, &ProjectChecks::progress, this, [this](const QString &what) {
        setActivity(what + QChar(0x2026));
        setStatus(what + QChar(0x2026));
    });
    connect(&m_checks, &ProjectChecks::finished, this, &Backend::checksFinished);
    // What `omarchy theme` reports, read when the theme menu opens.
    connect(&m_themeList, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this, [this](int code, QProcess::ExitStatus) {
        if (code != 0)
            return;
        m_themes.clear();
        for (const QString &line : QString::fromUtf8(m_themeList.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts))
            m_themes << line.trimmed();
        emit themesChanged();
    });
    connect(&m_themeCurrent, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this, [this](int code, QProcess::ExitStatus) {
        if (code != 0)
            return;
        m_currentTheme = QString::fromUtf8(m_themeCurrent.readAllStandardOutput()).trimmed();
        emit themesChanged();
    });
    connect(&m_themeSet, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this, [this](int code, QProcess::ExitStatus) {
        if (code != 0)
            setStatus(QString::fromLocal8Bit(m_themeSet.readAllStandardError()).trimmed().section('\n', -1));
        refreshThemes();
    });
    connect(&m_agentProbe, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this, &Backend::agentProbeFinished);
    refreshAgent();
}

Backend::~Backend() {
    if (m_process.state() != QProcess::NotRunning) {
        m_process.kill();
        m_process.waitForFinished(1000);
    }
    for (QProcess *process : {&m_agentProbe, &m_installer, &m_launcher}) {
        if (process->state() != QProcess::NotRunning) {
            process->kill();
            process->waitForFinished(1000);
        }
    }
}

void Backend::setProjectPath(const QString &path) {
    const QString cleaned = QDir::cleanPath(path.trimmed());
    if (cleaned.isEmpty() || cleaned == m_projectPath || !QDir(cleaned).exists())
        return;
    m_projectPath = cleaned;
    QSettings().setValue("workspace", cleaned);
    emit projectPathChanged();
    setStatus(tr("Project ready"));
}

void Backend::setCanEdit(bool canEdit) {
    if (canEdit == m_canEdit)
        return;
    m_canEdit = canEdit;
    emit canEditChanged();
}

QString Backend::agentName() const {
    return m_agent == "claude" ? QStringLiteral("Claude") : QStringLiteral("Codex");
}

void Backend::refreshAgent() {
    if (m_agentProbe.state() != QProcess::NotRunning)
        return;
    m_agentProbe.start("omarchy-default-agent", {});
}

void Backend::agentProbeFinished(int exitCode, QProcess::ExitStatus exitStatus) {
    const QString detected = QString::fromLocal8Bit(m_agentProbe.readAllStandardOutput()).trimmed();
    const bool available = exitStatus == QProcess::NormalExit && exitCode == 0 && !detected.isEmpty();
    const bool changed = detected != m_agent || available != m_agentAvailable;
    m_agent = detected;
    m_agentAvailable = available;
    if (changed) {
        loadModels();
        emit agentChanged();
    }
    if (!available)
        setStatus(tr("Choose an agent in the Omarchy Agents panel"));
    else if (!agentAvailable())
        setStatus(tr("Omavibe supports Codex and Claude; Omarchy selected %1").arg(m_agent));
    else
        setStatus(tr("Connected to %1 through Omarchy").arg(agentName()));
}

QString Backend::skillsDirectory() const {
    for (const QString &candidate : {QDir::homePath() + "/.agents/skills", QDir::homePath() + "/.claude/skills"})
        if (QDir(candidate + "/omarchy-make-app").exists())
            return candidate;
    return QDir::homePath() + "/.agents/skills";
}

// The briefing repeats the core of Omarchy's app guide so the agent need not
// read it. This is the guide it was last checked against; when Omarchy updates
// the guide the briefing may be behind, and the agent is told to read it.
static const char reviewedSkillHash[] = "6008508d4b4aa0c07ac42a8961819c838af50192a7a81d2d5c1ff7061f84d8fc";

bool Backend::skillChanged() const {
    QFile file(skillsDirectory() + "/omarchy-make-app/SKILL.md");
    if (!file.open(QIODevice::ReadOnly))
        return false; // no guide to disagree with
    return QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256).toHex() != reviewedSkillHash;
}

QString Backend::briefing() const {
    QFile file(":/knowledge/omarchy.md");
    QString text = file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
    text.replace("{{workspace}}", m_projectPath);
    text.replace("{{skills}}", skillsDirectory());
    text.replace("{{mode}}", m_canEdit ? "Mode: you can edit files in the workspace and run build commands."
                                       : "Mode: read-only. You cannot write files or run commands.");
    // The person already said what to build: give the agent only that part
    // (and how to work), not the choice between all of them. A shorter
    // briefing is cheaper and the agent starts sooner.
    static const QHash<QString, QString> sections{{"app", "## A."}, {"webapp", "## B."}, {"game", "## C."},
                                                  {"theme", "## D."}, {"plugin", "## E."}};
    static const QHash<QString, QString> names{{"app", "a native desktop app"}, {"webapp", "a web app"},
                                               {"game", "a browser game"}, {"theme", "a theme"},
                                               {"plugin", "a shell plugin"}};
    if (skillChanged() && (m_kind.isEmpty() || m_kind == "app"))
        text.replace("## How to work", "## The guide changed\n\nOmarchy's app guide is newer than this briefing. Before building an app, read the "
                                       "\"Omarchy conventions\" and \"Loop\" sections of " + skillsDirectory()
                                       + "/omarchy-make-app/SKILL.md; where they differ from section A, follow the guide.\n\n## How to work");
    if (!sections.contains(m_kind))
        return text;
    const QStringList parts = text.split(QRegularExpression("(?m)^(?=## )"));
    QString result = parts.value(0).trimmed() + "\n\nThe person chose what to build: " + names.value(m_kind)
                     + ". Do not ask which kind it is; start on it.\n\n";
    for (const QString &part : parts)
        if (part.startsWith(sections.value(m_kind)) || part.startsWith("## How to work") || part.startsWith("## The guide changed"))
            result += part.trimmed() + "\n\n";
    return result.trimmed() + "\n";
}

void Backend::setKind(const QString &kind) {
    static const QStringList kinds{"app", "webapp", "game", "theme", "plugin"};
    const QString value = kinds.contains(kind) ? kind : QString();
    if (value == m_kind)
        return;
    m_kind = value;
    emit kindChanged();
    if (!m_messages.isEmpty())
        saveSession();
}

QString Backend::promptFor(const QString &message) const {
    QString prompt;
    if (m_agent != "claude")
        prompt = briefing() + "\n\n---\n\n";
    if (!m_conversation.isEmpty()) {
        prompt += "Previous messages in this chat:\n";
        for (const QString &entry : m_conversation)
            prompt += entry + "\n";
        prompt += "\n";
    }
    return prompt + "User message:\n" + message;
}

// Commands Claude may run on its own while it can edit: building, testing and
// looking at an app, scaffolding a project, and git. Anything else is refused
// in a headless run, which is the point.
QStringList Backend::claudeAllowedTools() const {
    QStringList tools{"Bash(cd:*)", "Bash(mkdir:*)", "Bash(cp:*)", "Bash(ls:*)", "Bash(ss:*)", "Bash(git:*)",
                      "Bash(cmake -S:*)", "Bash(cmake --build:*)", "Bash(node --check:*)", "Bash(bin/build:*)", "Bash(bin/test:*)", "Bash(./bin/build:*)",
                      "Bash(./bin/test:*)", "Bash(omarchy agent look:*)", "Bash(/usr/lib/qt6/bin/qmllint:*)",
                      "Bash(" + skillsDirectory() + "/omarchy-make-app/scaffold:*)",
                      // Reading what the scaffold's pipes and a failed build print.
                      "Bash(tail:*)", "Bash(head:*)", "Bash(grep:*)", "Bash(wc:*)",
                      // The screenshot `omarchy agent look` saves, so it can check its own layout.
                      "Read(//tmp/look-*.png)",
                      // The skills are symlinks into Omarchy's folder, and a rule is matched against where the link leads.
                      "Read(/" + skillsDirectory() + "/**)", "Read(//usr/share/omarchy/default/agents/skills/**)"};
    return tools;
}

void Backend::sendMessage(const QString &message) {
    if (message.trimmed().isEmpty() || busy())
        return;
    m_autoFixes = 0;
    run(message.trimmed(), true);
}

// One run of the agent. A message that is not `visible` is Omavibe's own, the
// failed checks sent back for fixing: it is kept for the agent, not shown as
// something the person said.
void Backend::run(const QString &trimmed, bool visible) {
    if (!agentAvailable()) {
        setStatus(m_agent.isEmpty() ? tr("No Omarchy agent is selected")
                                    : tr("Omavibe supports Codex and Claude; Omarchy selected %1").arg(m_agent));
        return;
    }

    m_stopped = false;
    m_stderr.clear();
    m_answer.clear();
    m_touched.clear();
    m_shots.clear();
    m_live.clear();
    m_streamedBlocks = 0;
    if (visible) {
        appendMessage("user", trimmed);
        m_conversation << "User: " + trimmed;
    } else {
        m_conversation << "User (sent by Omavibe after its checks): " + trimmed;
    }
    saveSession();
    setActivity(tr("Working…"));
    setStatus(tr("Thinking with %1…").arg(agentName()));
    m_runTime.start();

    // Read-only by default; editing files is an explicit switch in the window.
    m_process.setWorkingDirectory(m_projectPath);
    if (m_agent == "claude") {
        // The briefing is a system prompt, and the message goes in on stdin,
        // so neither shows up in the process list.
        QStringList arguments{"-p", "--output-format", "stream-json", "--verbose", "--include-partial-messages",
                              "--no-session-persistence",
                              "--append-system-prompt", briefing(), "--permission-mode",
                              m_canEdit ? "acceptEdits" : "plan"};
        if (!m_model.isEmpty())
            arguments << "--model" << m_model;
        if (!m_effort.isEmpty())
            arguments << "--effort" << m_effort;
        if (m_canEdit)
            arguments << "--allowedTools" << claudeAllowedTools();
        m_process.start("claude", arguments);
        m_process.write(promptFor(trimmed).toUtf8());
    } else {
        QStringList arguments{"exec", "--json", "--ephemeral", "--sandbox",
                              m_canEdit ? "workspace-write" : "read-only", "--skip-git-repo-check",
                              "--cd", m_projectPath};
        if (!m_model.isEmpty())
            arguments << "-m" << m_model;
        if (!m_effort.isEmpty())
            arguments << "-c" << "model_reasoning_effort=\"" + m_effort + "\"";
        arguments << promptFor(trimmed);
        m_process.start("codex", arguments);
    }
    // codex also reads stdin to its end, claude takes its message from it:
    // either way a pipe left open would leave the agent waiting forever.
    m_process.closeWriteChannel();
}

// Stops the answer in progress; what was said so far stays in the chat.
void Backend::stop() {
    if (!busy())
        return;
    if (m_checks.running()) {
        m_checks.cancel();
        setActivity({});
        setStatus(tr("Stopped"));
        return;
    }
    m_stopped = true;
    m_process.terminate();
}

void Backend::clearConversation() {
    if (busy())
        return;
    m_messages.clear();
    m_conversation.clear();
    m_artifact.clear();
    m_sessionId.clear();
    m_sessionTitle.clear();
    m_kind.clear();
    emit kindChanged();
    emit sessionsChanged();
    emit messagesChanged();
    emit artifactChanged();
    setStatus(agentAvailable() ? tr("Ready") : tr("Choose an agent in the Omarchy Agents panel"));
}

void Backend::appendMessage(const QString &role, const QString &text) {
    QVariantMap message;
    message.insert("role", role);
    message.insert("text", text);
    m_messages.append(message);
    emit messagesChanged();
}

void Backend::setActivity(const QString &activity) {
    if (activity == m_activity)
        return;
    m_activity = activity;
    emit activityChanged();
}

// A step is something the agent did: it stays in the chat as a quiet line, and
// is what the window says the agent is doing now.
void Backend::addStep(const QString &text) {
    setActivity(text);
    if (!m_messages.isEmpty() && m_messages.last().toMap().value("role") == "step"
        && m_messages.last().toMap().value("text") == text)
        return;
    appendMessage("step", text);
}

// A path the way a person says it: inside the workspace, relative to it.
QString Backend::shown(const QString &path) const {
    if (path.startsWith(m_projectPath + "/"))
        return path.mid(m_projectPath.size() + 1);
    if (path.startsWith(QDir::homePath() + "/"))
        return "~" + path.mid(QDir::homePath().size());
    return path;
}

QString Backend::describeClaudeTool(const QString &name, const QJsonObject &input) const {
    const QString path = shown(input.value("file_path").toString(input.value("path").toString()));
    if (name == "Read")
        return tr("Reading %1").arg(path);
    if (name == "Edit" || name == "MultiEdit" || name == "NotebookEdit")
        return tr("Editing %1").arg(path);
    if (name == "Write")
        return tr("Writing %1").arg(path);
    if (name == "Bash")
        return tr("Running %1").arg(shortCommand(input.value("command").toString()));
    if (name == "Grep" || name == "Glob")
        return tr("Searching for %1").arg(input.value("pattern").toString());
    if (name == "WebSearch" || name == "WebFetch")
        return tr("Searching the web");
    if (name == "Task" || name == "Agent")
        return tr("Asking a helper agent");
    if (name == "Skill")
        return tr("Reading the %1 guide").arg(input.value("skill").toString());
    return tr("Using %1").arg(name);
}

QString Backend::textFromAgentItem(const QJsonObject &item) const {
    const QString itemType = item.value("type").toString().toLower();
    if (itemType != "agent_message" && itemType != "agentmessage")
        return {};

    if (item.value("text").isString())
        return item.value("text").toString();
    if (item.value("output_text").isString())
        return item.value("output_text").toString();
    if (item.value("content").isString())
        return item.value("content").toString();

    QString result;
    const QJsonArray content = item.value("content").toArray();
    for (const QJsonValue &part : content) {
        const QJsonObject object = part.toObject();
        const QString partType = object.value("type").toString().toLower();
        if (partType == "text" || partType == "output_text" || object.contains("text"))
            result += object.value("text").toString();
    }
    return result;
}

void Backend::parseEventLine(const QByteArray &line) {
    const QJsonDocument document = QJsonDocument::fromJson(line);
    if (!document.isObject()) {
        const QString text = QString::fromUtf8(line).trimmed();
        if (!text.isEmpty())
            showAssistantText(text);
        return;
    }
    if (m_agent == "claude")
        parseClaudeEvent(document.object());
    else
        parseCodexEvent(document.object());
}

// Codex's `exec --json`: items start and complete; a command or a file change
// is a step, an agent_message is something said.
void Backend::parseCodexEvent(const QJsonObject &event) {
    const QString type = event.value("type").toString();
    const QJsonObject item = event.value("item").toObject();
    const QString itemType = item.value("type").toString().toLower();
    if (type == "item.started") {
        if (itemType == "command_execution") {
            addStep(tr("Running %1").arg(shortCommand(item.value("command").toString())));
        } else if (itemType == "file_change") {
            const QJsonObject change = item.value("changes").toArray().first().toObject();
            noteTouched(change.value("path").toString());
            const QString path = shown(change.value("path").toString());
            addStep(change.value("kind").toString() == "add" ? tr("Writing %1").arg(path)
                                                               : tr("Editing %1").arg(path));
        } else if (itemType == "web_search") {
            addStep(tr("Searching the web"));
        } else if (itemType == "reasoning") {
            setActivity(tr("Thinking…"));
        }
        return;
    }
    if (type == "item.completed" && itemType == "command_execution")
        noteScreenshots(item.value("aggregated_output").toString());
    QString text;
    if (type == "item.completed" || type == "item.updated" || type == "item_completed")
        text = textFromAgentItem(item);
    if (text.isEmpty() && type == "message")
        text = event.value("text").toString();
    if (!text.isEmpty())
        showAssistantText(text);
}

// Claude Code's stream-json: "stream_event"s carry the answer as it is
// written, "assistant" events carry each finished block (text, thinking,
// tool_use), "user" events carry what the tools returned, and a final "result"
// event says whether the run failed.
void Backend::parseClaudeEvent(const QJsonObject &event) {
    const QString type = event.value("type").toString();
    if (type == "stream_event") {
        const QJsonObject inner = event.value("event").toObject();
        const QString innerType = inner.value("type").toString();
        if (innerType == "content_block_start" && inner.value("content_block").toObject().value("type") == "text") {
            ++m_streamedBlocks;
            m_live.clear();
        } else if (innerType == "content_block_delta") {
            const QJsonObject delta = inner.value("delta").toObject();
            if (delta.value("type") == "text_delta" && m_streamedBlocks > 0) {
                m_live += delta.value("text").toString();
                setActivity(tr("Writing the answer…"));
                if (!m_liveTimer.isActive())
                    m_liveTimer.start();
            }
        }
    } else if (type == "system" && event.value("subtype").toString() == "init") {
        if (!event.value("model").toString().isEmpty())
            learnModel(event.value("model").toString());
    } else if (type == "assistant") {
        for (const QJsonValue &block : event.value("message").toObject().value("content").toArray()) {
            const QJsonObject object = block.toObject();
            const QString blockType = object.value("type").toString();
            if (blockType == "text" && !object.value("text").toString().trimmed().isEmpty()) {
                // What was streamed is now complete: it becomes the message.
                if (m_streamedBlocks > 0)
                    --m_streamedBlocks;
                m_live.clear();
                emit liveTextChanged();
                showAssistantText(object.value("text").toString());
            } else if (blockType == "tool_use") {
                const QString tool = object.value("name").toString();
                const QJsonObject input = object.value("input").toObject();
                if (tool == "Write" || tool == "Edit" || tool == "MultiEdit")
                    noteTouched(input.value("file_path").toString());
                addStep(describeClaudeTool(tool, input));
                if (tool == "Read")
                    noteScreenshots(input.value("file_path").toString());
            } else if (blockType == "thinking")
                setActivity(tr("Thinking…"));
        }
    } else if (type == "user") {
        // What a tool printed: a screenshot it made is shown in the chat.
        for (const QJsonValue &block : event.value("message").toObject().value("content").toArray()) {
            const QJsonValue content = block.toObject().value("content");
            if (content.isString())
                noteScreenshots(content.toString());
            else
                for (const QJsonValue &part : content.toArray())
                    noteScreenshots(part.toObject().value("text").toString());
        }
    } else if (type == "result" && event.value("is_error").toBool()) {
        appendMessage("error", event.value("result").toString(tr("%1 finished with an error (%2)")
                                                                 .arg(agentName()).arg(1)));
        m_answer = "error";
    }
}

// A screenshot from `omarchy agent look` is copied next to the history, so it
// is still there when /tmp is cleaned and the conversation is opened again,
// and appears in the chat where the agent looked at it.
void Backend::noteScreenshots(const QString &text) {
    static const QRegularExpression screenshot("/tmp/look-[A-Za-z0-9_-]+\\.png");
    for (auto matches = screenshot.globalMatch(text); matches.hasNext();) {
        const QString path = matches.next().captured();
        if (m_shots.contains(path) || !QFile::exists(path))
            continue;
        m_shots.insert(path);
        const QString folder = dataDirectory() + "/shots";
        QDir().mkpath(folder);
        const QString target = folder + "/" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmsszzz") + ".png";
        if (QFile::copy(path, target))
            appendMessage("image", target);
    }
}

// What was streamed so far becomes a message: when the run is stopped or ends.
void Backend::commitLive() {
    if (m_live.trimmed().isEmpty())
        return;
    const QString text = m_live;
    m_live.clear();
    emit liveTextChanged();
    showAssistantText(text);
}

// Text continues the answer when nothing was done in between, and starts a new
// one after a step.
void Backend::showAssistantText(const QString &text) {
    if (!m_messages.isEmpty() && m_messages.last().toMap().value("role") == "assistant") {
        QVariantMap last = m_messages.last().toMap();
        last["text"] = last.value("text").toString() + "\n\n" + text;
        m_messages.last() = last;
        emit messagesChanged();
    } else {
        appendMessage("assistant", text);
    }
    m_answer += (m_answer.isEmpty() ? "" : "\n\n") + text;
    setActivity(tr("Writing the answer…"));
}

void Backend::readOutput() {
    m_stdoutBuffer += m_process.readAllStandardOutput();
    while (true) {
        const qsizetype newline = m_stdoutBuffer.indexOf('\n');
        if (newline < 0)
            break;
        const QByteArray line = m_stdoutBuffer.left(newline);
        m_stdoutBuffer.remove(0, newline + 1);
        if (!line.trimmed().isEmpty())
            parseEventLine(line);
    }
}

// stderr is mostly warnings (codex prints some on every run), so it only
// reaches the status line; a failed run shows its last words in processFinished.
void Backend::readError() {
    m_stderr += QString::fromLocal8Bit(m_process.readAllStandardError());
    const QString last = m_stderr.trimmed().split('\n').constLast().trimmed();
    if (!last.isEmpty())
        setStatus(last);
}

void Backend::processFinished(int exitCode, QProcess::ExitStatus exitStatus) {
    readOutput();
    if (!m_stdoutBuffer.trimmed().isEmpty()) {
        parseEventLine(m_stdoutBuffer);
        m_stdoutBuffer.clear();
    }
    m_streamedBlocks = 0;
    commitLive();
    // However the run ended, the conversation as it now stands is kept.
    struct Keep {
        Backend *backend;
        ~Keep() { backend->saveSession(); }
    } keep{this};
    setActivity({});
    if (m_stopped) {
        m_stopped = false;
        setStatus(tr("Stopped"));
        return;
    }
    if (exitStatus != QProcess::NormalExit || exitCode != 0) {
        const QString message = tr("%1 finished with an error (%2)").arg(agentName()).arg(exitCode);
        appendMessage("error", m_stderr.trimmed().isEmpty() ? message : m_stderr.trimmed());
        setStatus(message);
        return;
    }
    if (m_answer.isEmpty())
        appendMessage("error", tr("%1 returned no message").arg(agentName()));
    else if (m_answer != "error")
        m_conversation << "Assistant: " + m_answer;
    setStatus(tr("Ready"));
    detectArtifact();
    startChecks();

    // A long run is often left in the background: say when it is done.
    if (m_runTime.elapsed() > 10000 && QGuiApplication::platformName() != "offscreen"
        && QGuiApplication::applicationState() != Qt::ApplicationActive)
        QProcess::startDetached("notify-send", {"-a", "Omavibe", tr("Omavibe"), tr("The answer is ready")});
}

void Backend::setStatus(const QString &status) {
    if (status == m_status)
        return;
    m_status = status;
    emit statusChanged();
}

void Backend::chooseFolder() {
    m_picker.pick(tr("Choose a workspace"));
}

void Backend::noteTouched(const QString &path) {
    if (path.isEmpty())
        return;
    const QString absolute = QDir::isAbsolutePath(path) ? path : m_projectPath + "/" + path;
    m_touched.removeAll(absolute);
    m_touched << absolute;
}

// What the agent built, from the files it wrote: the nearest folder above the
// newest one that is a web app (an install.sh), a native app (a CMake project
// with a binary), or a game in Game Vibes. Later builds win.
void Backend::detectArtifact() {
    QVariantMap found;
    const QString games = QDir::homePath() + "/Games/vibes/";
    for (qsizetype i = m_touched.size() - 1; i >= 0 && found.isEmpty(); --i) {
        QDir dir(QFileInfo(m_touched.at(i)).absolutePath());
        while (found.isEmpty() && (dir.absolutePath() + "/").startsWith(m_projectPath + "/")) {
            const QString root = dir.absolutePath();
            if (QFile install(root + "/install.sh"); install.open(QIODevice::ReadOnly)) {
                const QString script = QString::fromUtf8(install.readAll());
                const auto title = QRegularExpression("title=\"([^\"]+)\"").match(script);
                const auto port = QRegularExpression("port=([0-9]+)").match(script);
                if (title.hasMatch() && port.hasMatch()) {
                    const bool installed =
                        QFile::exists(QDir::homePath() + "/.local/share/applications/" + title.captured(1) + ".desktop");
                    found = {{"kind", "webapp"}, {"title", title.captured(1)}, {"dir", root},
                             {"port", port.captured(1)}, {"installed", installed},
                             {"label", installed ? tr("Open %1").arg(title.captured(1))
                                                 : tr("Install and open %1").arg(title.captured(1))}};
                }
            } else if (QFile cmake(root + "/CMakeLists.txt"); cmake.open(QIODevice::ReadOnly)) {
                const auto name = QRegularExpression("project\\(\\s*([A-Za-z0-9_-]+)").match(QString::fromUtf8(cmake.readAll()));
                if (name.hasMatch() && QFileInfo(root + "/build/" + name.captured(1)).isExecutable())
                    found = {{"kind", "app"}, {"title", name.captured(1)}, {"dir", root},
                             {"launcher", QFile::exists(QDir::homePath() + "/.local/share/applications/" + name.captured(1) + ".desktop")},
                             {"label", tr("Run %1").arg(name.captured(1))}};
            } else if (root.startsWith(games) && QFile::exists(root + "/index.html")) {
                found = {{"kind", "game"}, {"title", QFileInfo(root).fileName()}, {"dir", root},
                         {"label", tr("Play %1").arg(QFileInfo(root).fileName())}};
            }
            if (root == m_projectPath || !dir.cdUp())
                break;
        }
    }
    if (found == m_artifact)
        return;
    m_artifact = found;
    emit artifactChanged();
}

void Backend::openArtifact() {
    const QString kind = m_artifact.value("kind").toString();
    const QString dir = m_artifact.value("dir").toString();
    const QString title = m_artifact.value("title").toString();
    if (kind == "webapp")
        QProcess::startDetached("omarchy-launch-webapp", {"http://127.0.0.1:" + m_artifact.value("port").toString()});
    else if (kind == "app")
        QProcess::startDetached(dir + "/build/" + title, {}, dir);
    else if (kind == "game")
        QProcess::startDetached("omarchy-games-vibes-launch", {title});
}

// A web app is installed first (its install.sh, which the user asked for by
// pressing the button), then opened; the others open at once.
void Backend::launchArtifact() {
    if (m_artifact.isEmpty() || m_installer.state() != QProcess::NotRunning)
        return;
    if (m_artifact.value("kind") == "webapp" && !m_artifact.value("installed").toBool()) {
        setStatus(tr("Installing %1…").arg(m_artifact.value("title").toString()));
        m_installer.setWorkingDirectory(m_artifact.value("dir").toString());
        m_installer.start("bash", {m_artifact.value("dir").toString() + "/install.sh"});
        m_installer.closeWriteChannel();
        return;
    }
    openArtifact();
}

// The step an Omarchy app ends on: `cmake --install build --prefix ~/.local`
// puts it in the launcher (Super+Space). It is a button, so the person asked.
void Backend::installToLauncher() {
    if (m_artifact.value("kind") != "app" || m_launcher.state() != QProcess::NotRunning)
        return;
    setStatus(tr("Adding %1 to the app launcher…").arg(m_artifact.value("title").toString()));
    m_launcher.setWorkingDirectory(m_artifact.value("dir").toString());
    m_launcher.start("cmake", {"--install", "build", "--prefix", QDir::homePath() + "/.local"});
    m_launcher.closeWriteChannel();
}

void Backend::showArtifactFolder() {
    if (!m_artifact.isEmpty())
        QDesktopServices::openUrl(QUrl::fromLocalFile(m_artifact.value("dir").toString()));
}

// Claude takes aliases that always mean the newest model of a kind; Codex
// lists what the signed-in account offers in its own cache.
void Backend::loadModels() {
    const QString configured = [&] {
        const QString home = qEnvironmentVariable("CODEX_HOME", QDir::homePath() + "/.codex");
        QFile config(home + "/config.toml");
        if (m_agent != "codex" || !config.open(QIODevice::ReadOnly))
            return QString();
        while (!config.atEnd()) {
            const QString line = QString::fromUtf8(config.readLine()).trimmed();
            if (line.startsWith('[')) // models are set before the first table
                break;
            if (line.startsWith("model ") || line.startsWith("model="))
                return line.section('=', 1).trimmed().remove('"');
        }
        return QString();
    }();

    m_models.clear();
    m_models.append(QVariantMap{{"id", ""}, {"name", tr("Default")},
                                {"description", configured.isEmpty() ? tr("What the agent is set to use")
                                                                     : tr("Set in the agent: %1").arg(configured)}});
    // What the default was the last time the agent ran, so the button can say so.
    m_defaultName = QSettings().value("modelName/" + m_agent + "/default").toString();
    const QStringList standard{"low", "medium", "high", "xhigh", "max"};
    if (m_agent == "claude") {
        // The versions as last known: what Claude reported when it last ran
        // (see learnModel), else the current ones.
        const QList<QPair<QString, QString>> known{{"fable", "Fable 5.2"}, {"opus", "Opus 5.5"},
                                                   {"sonnet", "Sonnet 5.5"}, {"haiku", "Haiku 5.5"}};
        for (const auto &[alias, name] : known)
            m_models.append(QVariantMap{{"id", alias},
                                        {"name", QSettings().value("modelName/claude/" + alias, name).toString()},
                                        {"description", QString()}, {"efforts", standard}});
    } else if (m_agent == "codex") {
        QFile cache(qEnvironmentVariable("CODEX_HOME", QDir::homePath() + "/.codex") + "/models_cache.json");
        if (cache.open(QIODevice::ReadOnly)) {
            const QJsonValue root = QJsonDocument::fromJson(cache.readAll()).object().value("models");
            for (const QJsonValue &entry : root.toArray()) {
                const QJsonObject model = entry.toObject();
                if (model.value("visibility").toString() != "list" || model.value("slug").toString().isEmpty())
                    continue;
                QStringList levels;
                for (const QJsonValue &level : model.value("supported_reasoning_levels").toArray())
                    levels << level.toObject().value("effort").toString();
                m_models.append(QVariantMap{{"id", model.value("slug").toString()},
                                            {"name", model.value("display_name").toString(model.value("slug").toString())},
                                            {"description", model.value("description").toString()},
                                            {"efforts", levels.isEmpty() ? standard : levels}});
            }
        }
    }

    // What was chosen last time for this agent, if it is still on offer.
    QSettings settings;
    const QString saved = settings.value("model/" + m_agent).toString();
    m_model.clear();
    for (const QVariant &entry : m_models)
        if (entry.toMap().value("id").toString() == saved)
            m_model = saved;
    m_effort = settings.value("effort/" + m_agent).toString();
    if (!efforts().contains(m_effort))
        m_effort.clear();
    emit modelsChanged();
    emit modelChanged();
}

QString Backend::modelName() const {
    for (const QVariant &entry : m_models)
        if (entry.toMap().value("id").toString() == m_model)
            return m_model.isEmpty() ? (m_defaultName.isEmpty() ? tr("Default model") : m_defaultName)
                                     : entry.toMap().value("name").toString();
    return tr("Default model");
}

// The reasoning levels the chosen model supports; the default model offers
// the standard set, which the agent clamps to what its own default can do.
QStringList Backend::efforts() const {
    for (const QVariant &entry : m_models)
        if (entry.toMap().value("id").toString() == m_model && entry.toMap().contains("efforts"))
            return entry.toMap().value("efforts").toStringList();
    return {"low", "medium", "high", "xhigh", "max"};
}

// "claude-sonnet-5-5[1m]" -> "Sonnet 5.5"; "claude-opus-4-1-20250805" -> "Opus 4.1".
QString Backend::prettyModelId(const QString &id) {
    QString name = id;
    name.remove(QRegularExpression("\\[.*\\]$"));
    name.remove(QRegularExpression("-\\d{8}$"));
    if (name.startsWith("claude-"))
        name.remove(0, 7);
    const QStringList parts = name.split('-');
    if (parts.isEmpty() || parts.first().isEmpty())
        return id;
    QStringList digits;
    for (int i = 1; i < parts.size(); ++i)
        digits << parts[i];
    const QString family = parts.first().left(1).toUpper() + parts.first().mid(1);
    return digits.isEmpty() ? family : family + " " + digits.join('.');
}

// Claude says which model answered, so the names in the window are the real
// ones: remembered, and shown from then on.
void Backend::learnModel(const QString &id) {
    const QString name = prettyModelId(id);
    const QString family = name.section(' ', 0, 0).toLower();
    QSettings settings;
    bool changed = false;
    if (m_model.isEmpty()) {
        if (m_defaultName != name) {
            m_defaultName = name;
            settings.setValue("modelName/claude/default", name);
            changed = true;
        }
    }
    for (QVariant &entry : m_models) {
        QVariantMap map = entry.toMap();
        if (map.value("id").toString() == family && map.value("name").toString() != name) {
            map["name"] = name;
            entry = map;
            settings.setValue("modelName/claude/" + family, name);
            changed = true;
        }
    }
    if (changed) {
        emit modelsChanged();
        emit modelChanged();
    }
}

void Backend::setZoom(qreal zoom) {
    zoom = qBound(0.7, qRound(zoom * 10) / 10.0, 1.8);
    if (qFuzzyCompare(zoom, m_zoom))
        return;
    m_zoom = zoom;
    QSettings().setValue("zoom", zoom);
    emit zoomChanged();
}

void Backend::zoomBy(int steps) { setZoom(m_zoom + steps * 0.1); }
void Backend::resetZoom() { setZoom(1.0); }

void Backend::refreshThemes() {
    if (QStandardPaths::findExecutable("omarchy").isEmpty())
        return;
    for (QProcess *process : {&m_themeList, &m_themeCurrent})
        if (process->state() != QProcess::NotRunning)
            return;
    m_themeList.start("omarchy", {"theme", "list"});
    m_themeCurrent.start("omarchy", {"theme", "current"});
}

// Omarchy changes the theme for the whole desktop; this window follows it like
// every other app does.
void Backend::setTheme(const QString &name) {
    if (name.isEmpty() || m_themeSet.state() != QProcess::NotRunning)
        return;
    m_currentTheme = name;
    emit themesChanged();
    m_themeSet.start("omarchy", {"theme", "set", name});
}

void Backend::nextWallpaper() {
    QProcess::startDetached("omarchy", {"theme", "bg", "next"});
}

void Backend::setSidebarOpen(bool open) {
    if (open == m_sidebarOpen)
        return;
    m_sidebarOpen = open;
    QSettings().setValue("sidebar/open", open);
    emit sidebarChanged();
}

void Backend::setSidebarWidth(int width) {
    width = qBound(180, width, 420);
    if (width == m_sidebarWidth)
        return;
    m_sidebarWidth = width;
    QSettings().setValue("sidebar/width", width);
    emit sidebarChanged();
}

void Backend::setModel(const QString &id) {
    if (id == m_model)
        return;
    bool known = id.isEmpty();
    for (const QVariant &entry : m_models)
        known = known || entry.toMap().value("id").toString() == id;
    if (!known)
        return;
    m_model = id;
    QSettings().setValue("model/" + m_agent, id);
    // An effort this model doesn't have would be refused by the agent.
    if (!efforts().contains(m_effort)) {
        m_effort.clear();
        QSettings().setValue("effort/" + m_agent, QString());
    }
    emit modelChanged();
}

void Backend::setEffort(const QString &effort) {
    if (effort == m_effort || (!effort.isEmpty() && !efforts().contains(effort)))
        return;
    m_effort = effort;
    QSettings().setValue("effort/" + m_agent, effort);
    emit modelChanged();
}

// Where the app keeps what it makes: the conversations and their screenshots.
QString Backend::dataDirectory() const {
    if (const QString env = qEnvironmentVariable("OMAVIBE_DATA"); !env.isEmpty())
        return env;
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/omavibe";
}

// Each conversation is one JSON file, written whole and atomically, and a new
// one is started by the first message after "clear". Only what the agent
// needs to carry on (the messages and the text it was given) is kept.
void Backend::saveSession() {
    bool hasUser = false;
    for (const QVariant &message : std::as_const(m_messages))
        hasUser = hasUser || message.toMap().value("role") == "user";
    if (!hasUser)
        return;
    if (m_sessionId.isEmpty())
        m_sessionId = QDateTime::currentDateTime().toString("yyyyMMdd-HHmmsszzz");
    QString title;
    for (const QVariant &message : std::as_const(m_messages))
        if (message.toMap().value("role") == "user") {
            title = message.toMap().value("text").toString().simplified();
            break;
        }
    if (title.size() > 70)
        title = title.left(69) + QChar(0x2026);
    if (!m_sessionTitle.isEmpty())
        title = m_sessionTitle;

    QJsonObject object;
    object["id"] = m_sessionId;
    object["title"] = title;
    object["customTitle"] = !m_sessionTitle.isEmpty();
    object["updated"] = QDateTime::currentDateTime().toString(Qt::ISODate);
    object["workspace"] = m_projectPath;
    object["agent"] = m_agent;
    object["messages"] = QJsonArray::fromVariantList(m_messages);
    object["conversation"] = QJsonArray::fromStringList(m_conversation);
    object["artifact"] = QJsonObject::fromVariantMap(m_artifact);
    object["kind"] = m_kind;

    const QString folder = dataDirectory() + "/history";
    QDir().mkpath(folder);
    QSaveFile file(folder + "/" + m_sessionId + ".json");
    file.setDirectWriteFallback(false);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(object).toJson(QJsonDocument::Compact));
        file.commit();
    }
    loadSessions();
}

void Backend::loadSessions() {
    QVariantList sessions;
    const QFileInfoList files = QDir(dataDirectory() + "/history").entryInfoList({"*.json"}, QDir::Files, QDir::Name | QDir::Reversed);
    for (const QFileInfo &info : files) {
        QFile file(info.absoluteFilePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QJsonObject object = QJsonDocument::fromJson(file.readAll()).object();
        if (object.value("id").toString().isEmpty())
            continue;
        sessions.append(QVariantMap{{"id", object.value("id").toString()},
                                    {"title", object.value("title").toString()},
                                    {"updated", object.value("updated").toString()},
                                    {"workspace", object.value("workspace").toString()}});
        if (sessions.size() >= 100)
            break;
    }
    m_sessions = sessions;
    emit sessionsChanged();
}

void Backend::openSession(const QString &id) {
    if (busy() || id.isEmpty() || id.contains('/'))
        return;
    QFile file(dataDirectory() + "/history/" + id + ".json");
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QJsonObject object = QJsonDocument::fromJson(file.readAll()).object();
    if (object.isEmpty())
        return;
    m_sessionId = id;
    m_sessionTitle = object.value("customTitle").toBool() ? object.value("title").toString() : QString();
    m_messages = object.value("messages").toArray().toVariantList();
    m_conversation.clear();
    for (const QJsonValue &line : object.value("conversation").toArray())
        m_conversation << line.toString();
    m_artifact = object.value("artifact").toObject().toVariantMap();
    m_kind.clear();
    setKind(object.value("kind").toString());
    m_live.clear();
    const QString workspace = object.value("workspace").toString();
    if (!workspace.isEmpty() && QDir(workspace).exists())
        setProjectPath(workspace);
    emit messagesChanged();
    emit artifactChanged();
    emit liveTextChanged();
    emit sessionsChanged();
    setStatus(agentAvailable() ? tr("Ready") : tr("Choose an agent in the Omarchy Agents panel"));
}

void Backend::deleteSession(const QString &id) {
    if (id.isEmpty() || id.contains('/'))
        return;
    QFile::remove(dataDirectory() + "/history/" + id + ".json");
    if (id == m_sessionId) {
        m_sessionId.clear();
        m_sessionTitle.clear();
    }
    loadSessions();
}

void Backend::renameSession(const QString &id, const QString &title) {
    const QString name = title.simplified();
    if (name.isEmpty() || id.isEmpty() || id.contains('/'))
        return;
    const QString path = dataDirectory() + "/history/" + id + ".json";
    QFile read(path);
    if (!read.open(QIODevice::ReadOnly))
        return;
    QJsonObject object = QJsonDocument::fromJson(read.readAll()).object();
    read.close();
    if (object.isEmpty())
        return;
    object["title"] = name;
    object["customTitle"] = true;
    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly))
        return;
    file.write(QJsonDocument(object).toJson(QJsonDocument::Compact));
    if (!file.commit())
        return;
    if (id == m_sessionId)
        m_sessionTitle = name;
    loadSessions();
}

// What the agent built is checked by Omavibe, not left to the agent's word:
// only when it was allowed to edit and wrote something, and only for what has
// a check (an app, a web app, a game).
void Backend::startChecks() {
    const QString kind = m_artifact.value("kind").toString();
    if (!m_canEdit || m_touched.isEmpty() || m_stopped || m_checks.running()
        || (kind != "app" && kind != "webapp" && kind != "game"))
        return;
    setActivity(tr("Checking…"));
    m_checks.start(kind, m_artifact.value("dir").toString(), m_artifact.value("title").toString());
}

// The results are a card in the chat. When something failed the agent gets
// the failures to fix, twice at most, so a stubborn problem ends up with the
// person instead of looping.
void Backend::checksFinished(const QVariantList &results) {
    QStringList lines, images, failures;
    for (const QVariant &entry : results) {
        const QVariantMap result = entry.toMap();
        const bool ok = result.value("ok").toBool();
        const QString name = result.value("name").toString();
        const QString detail = result.value("detail").toString();
        lines << (ok ? "ok" : "fail") + QString("\t") + name + "\t" + detail.section('\n', 0, 0).left(160);
        if (!ok)
            failures << "- " + name + ":\n" + detail;
        if (!result.value("image").toString().isEmpty())
            images << result.value("image").toString();
    }
    setActivity({});
    if (lines.isEmpty())
        return;
    appendMessage("check", lines.join('\n'));
    noteScreenshots(images.join('\n'));
    if (failures.isEmpty()) {
        setStatus(tr("All checks passed"));
    } else if (m_autoFixes < 2 && agentAvailable()) {
        ++m_autoFixes;
        setStatus(tr("The checks found problems, %1 is fixing them").arg(agentName()));
        run(QStringLiteral("Omavibe ran its checks on what you built and some failed. Fix the causes, run the failing "
                           "command yourself to confirm, and stop; Omavibe checks again.\n\n")
                + failures.join("\n\n"),
            false);
        return;
    } else {
        setStatus(tr("The checks found problems"));
    }
    saveSession();
}
