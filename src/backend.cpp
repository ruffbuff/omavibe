#include "backend.h"

#include <QDir>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QFile>
#include <QGuiApplication>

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
    : QObject(parent), m_projectPath(QDir::currentPath()), m_status(tr("Checking Omarchy agent…")) {
    connect(&m_process, &QProcess::readyReadStandardOutput, this, &Backend::readOutput);
    connect(&m_process, &QProcess::readyReadStandardError, this, &Backend::readError);
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            setStatus(tr("Could not start %1: %2").arg(agentName(), m_process.errorString()));
    });
    connect(&m_process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this, &Backend::processFinished);
    connect(&m_process, &QProcess::stateChanged, this, [this] { emit busyChanged(); });
    connect(&m_agentProbe, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this, &Backend::agentProbeFinished);
    refreshAgent();
}

Backend::~Backend() {
    if (m_process.state() != QProcess::NotRunning) {
        m_process.kill();
        m_process.waitForFinished(1000);
    }
    if (m_agentProbe.state() != QProcess::NotRunning) {
        m_agentProbe.kill();
        m_agentProbe.waitForFinished(1000);
    }
}

void Backend::setProjectPath(const QString &path) {
    const QString cleaned = QDir::cleanPath(path.trimmed());
    if (cleaned.isEmpty() || cleaned == m_projectPath || !QDir(cleaned).exists())
        return;
    m_projectPath = cleaned;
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
    if (changed)
        emit agentChanged();
    if (!available)
        setStatus(tr("Choose an agent in the Omarchy Agents panel"));
    else if (!agentAvailable())
        setStatus(tr("Omachat supports Codex and Claude; Omarchy selected %1").arg(m_agent));
    else
        setStatus(tr("Connected to %1 through Omarchy").arg(agentName()));
}

QString Backend::skillsDirectory() const {
    for (const QString &candidate : {QDir::homePath() + "/.agents/skills", QDir::homePath() + "/.claude/skills"})
        if (QDir(candidate + "/omarchy-make-app").exists())
            return candidate;
    return QDir::homePath() + "/.agents/skills";
}

QString Backend::briefing() const {
    QFile file(":/knowledge/omarchy.md");
    QString text = file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
    text.replace("{{workspace}}", m_projectPath);
    text.replace("{{skills}}", skillsDirectory());
    text.replace("{{mode}}", m_canEdit ? "Mode: you can edit files in the workspace and run build commands."
                                       : "Mode: read-only. You cannot write files or run commands.");
    return text;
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
                      "Bash(cmake:*)", "Bash(node --check:*)", "Bash(bin/build:*)", "Bash(bin/test:*)", "Bash(./bin/build:*)",
                      "Bash(./bin/test:*)", "Bash(omarchy agent look:*)", "Bash(/usr/lib/qt6/bin/qmllint:*)",
                      "Bash(" + skillsDirectory() + "/omarchy-make-app/scaffold:*)",
                      // The screenshot `omarchy agent look` saves, so it can check its own layout.
                      "Read(//tmp/look-*.png)"};
    return tools;
}

void Backend::sendMessage(const QString &message) {
    const QString trimmed = message.trimmed();
    if (trimmed.isEmpty() || busy())
        return;
    if (!agentAvailable()) {
        setStatus(m_agent.isEmpty() ? tr("No Omarchy agent is selected")
                                    : tr("Omachat supports Codex and Claude; Omarchy selected %1").arg(m_agent));
        return;
    }

    m_stopped = false;
    m_stderr.clear();
    m_answer.clear();
    appendMessage("user", trimmed);
    m_conversation << "User: " + trimmed;
    setActivity(tr("Working…"));
    setStatus(tr("Thinking with %1…").arg(agentName()));
    m_runTime.start();

    // Read-only by default; editing files is an explicit switch in the window.
    m_process.setWorkingDirectory(m_projectPath);
    if (m_agent == "claude") {
        // The briefing is a system prompt, and the message goes in on stdin,
        // so neither shows up in the process list.
        QStringList arguments{"-p", "--output-format", "stream-json", "--verbose", "--no-session-persistence",
                              "--append-system-prompt", briefing(), "--permission-mode",
                              m_canEdit ? "acceptEdits" : "plan"};
        if (m_canEdit)
            arguments << "--allowedTools" << claudeAllowedTools();
        m_process.start("claude", arguments);
        m_process.write(promptFor(trimmed).toUtf8());
    } else {
        m_process.start("codex", {"exec", "--json", "--ephemeral", "--sandbox",
                                  m_canEdit ? "workspace-write" : "read-only", "--skip-git-repo-check",
                                  "--cd", m_projectPath, promptFor(trimmed)});
    }
    // codex also reads stdin to its end, claude takes its message from it:
    // either way a pipe left open would leave the agent waiting forever.
    m_process.closeWriteChannel();
}

// Stops the answer in progress; what was said so far stays in the chat.
void Backend::stop() {
    if (!busy())
        return;
    m_stopped = true;
    m_process.terminate();
}

void Backend::clearConversation() {
    if (busy())
        return;
    m_messages.clear();
    m_conversation.clear();
    emit messagesChanged();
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
    QString text;
    if (type == "item.completed" || type == "item.updated" || type == "item_completed")
        text = textFromAgentItem(item);
    if (text.isEmpty() && type == "message")
        text = event.value("text").toString();
    if (!text.isEmpty())
        showAssistantText(text);
}

// Claude Code's stream-json: "assistant" events carry text, thinking and
// tool_use blocks, and a final "result" event says whether the run failed.
void Backend::parseClaudeEvent(const QJsonObject &event) {
    const QString type = event.value("type").toString();
    if (type == "assistant") {
        for (const QJsonValue &block : event.value("message").toObject().value("content").toArray()) {
            const QJsonObject object = block.toObject();
            const QString blockType = object.value("type").toString();
            if (blockType == "text" && !object.value("text").toString().trimmed().isEmpty())
                showAssistantText(object.value("text").toString());
            else if (blockType == "tool_use")
                addStep(describeClaudeTool(object.value("name").toString(), object.value("input").toObject()));
            else if (blockType == "thinking")
                setActivity(tr("Thinking…"));
        }
    } else if (type == "result" && event.value("is_error").toBool()) {
        appendMessage("error", event.value("result").toString(tr("%1 finished with an error (%2)")
                                                                 .arg(agentName()).arg(1)));
        m_answer = "error";
    }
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

    // A long run is often left in the background: say when it is done.
    if (m_runTime.elapsed() > 10000 && QGuiApplication::platformName() != "offscreen"
        && QGuiApplication::applicationState() != Qt::ApplicationActive)
        QProcess::startDetached("notify-send", {"-a", "Omachat", tr("Omachat"), tr("The answer is ready")});
}

void Backend::setStatus(const QString &status) {
    if (status == m_status)
        return;
    m_status = status;
    emit statusChanged();
}
