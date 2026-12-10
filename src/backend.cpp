#include "backend.h"

#include <QDir>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>

namespace {
constexpr auto omarchyContext =
    "You are Omachat, an Omarchy-native coding assistant. "
    "When helping with an Omarchy application, follow the C++17, Qt 6, Qt Quick, "
    "CMake, live theme, live translation, RTL, portal, atomic-save, keyboard-first, "
    "offscreen-test, qmllint, and omarchy agent look app conventions. "
    "Prefer small incremental changes. Explain risks before changing files.\n\n";
}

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

QString Backend::promptFor(const QString &message) const {
    QString prompt = QString::fromLatin1(omarchyContext);
    prompt += "The current project directory is: " + m_projectPath + "\n";
    if (!m_conversation.isEmpty()) {
        prompt += "Previous messages in this chat:\n";
        for (const QString &entry : m_conversation)
            prompt += entry + "\n";
    }
    prompt += "\nUser message:\n" + message;
    return prompt;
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
    appendMessage("user", trimmed);
    m_conversation << "User: " + trimmed;
    appendMessage("activity", tr("Working…"));
    m_activityMessage = true;
    setStatus(tr("Thinking with %1…").arg(agentName()));

    // Read-only by default; editing files is an explicit switch in the window.
    m_process.setWorkingDirectory(m_projectPath);
    if (m_agent == "claude") {
        m_process.start("claude", {"-p", promptFor(trimmed), "--output-format", "stream-json", "--verbose",
                                   "--no-session-persistence", "--permission-mode",
                                   m_canEdit ? "acceptEdits" : "plan"});
    } else {
        m_process.start("codex", {"exec", "--json", "--ephemeral", "--sandbox",
                                  m_canEdit ? "workspace-write" : "read-only", "--skip-git-repo-check",
                                  "--cd", m_projectPath, promptFor(trimmed)});
    }
    // The prompt is an argument. codex also reads stdin to its end, so a pipe
    // that stays open would leave it waiting forever.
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
    m_activityMessage = false;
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
            appendMessage("assistant", text);
        return;
    }
    const QJsonObject event = document.object();
    if (m_agent == "claude") {
        parseClaudeEvent(event);
        return;
    }
    const QString type = event.value("type").toString();
    const QJsonObject item = event.value("item").toObject();
    QString text;
    if (type == "item.completed" || type == "item.updated" || type == "item_completed")
        text = textFromAgentItem(item);
    if (text.isEmpty() && type == "message")
        text = event.value("text").toString();
    if (!text.isEmpty())
        showAssistantText(text, {});
}

// The first text replaces the "Working…" line; later text continues the answer.
void Backend::showAssistantText(const QString &text, const QString &separator) {
    if (m_activityMessage && !m_messages.isEmpty()) {
        QVariantMap activity = m_messages.last().toMap();
        activity["role"] = "assistant";
        activity["text"] = text;
        m_messages.last() = activity;
        m_activityMessage = false;
        emit messagesChanged();
    } else if (!m_messages.isEmpty() && m_messages.last().toMap().value("role") == "assistant") {
        QVariantMap last = m_messages.last().toMap();
        last["text"] = last.value("text").toString() + separator + text;
        m_messages.last() = last;
        emit messagesChanged();
    } else {
        appendMessage("assistant", text);
    }
}

void Backend::failActivity(const QString &text) {
    if (!m_activityMessage || m_messages.isEmpty())
        return;
    QVariantMap activity = m_messages.last().toMap();
    activity["role"] = "error";
    activity["text"] = text;
    m_messages.last() = activity;
    m_activityMessage = false;
    emit messagesChanged();
}

// Claude Code's stream-json: "assistant" events carry text and tool_use blocks,
// and a final "result" event says whether the run failed.
void Backend::parseClaudeEvent(const QJsonObject &event) {
    const QString type = event.value("type").toString();
    if (type == "assistant") {
        for (const QJsonValue &block : event.value("message").toObject().value("content").toArray()) {
            const QJsonObject object = block.toObject();
            const QString blockType = object.value("type").toString();
            if (blockType == "text" && !object.value("text").toString().trimmed().isEmpty())
                showAssistantText(object.value("text").toString(), "\n\n");
        }
    } else if (type == "result" && event.value("is_error").toBool()) {
        failActivity(event.value("result").toString(tr("%1 finished with an error (%2)").arg(agentName()).arg(1)));
    }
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
    if (m_stopped) {
        m_stopped = false;
        if (m_activityMessage && !m_messages.isEmpty()) {
            m_messages.removeLast();
            m_activityMessage = false;
            emit messagesChanged();
        }
        setStatus(tr("Stopped"));
        return;
    }
    if (exitStatus != QProcess::NormalExit || exitCode != 0) {
        const QString message = tr("%1 finished with an error (%2)").arg(agentName()).arg(exitCode);
        failActivity(m_stderr.trimmed().isEmpty() ? message : m_stderr.trimmed());
        setStatus(message);
        return;
    }
    failActivity(tr("%1 returned no message").arg(agentName()));
    if (!m_messages.isEmpty() && m_messages.last().toMap().value("role") == "assistant")
        m_conversation << "Assistant: " + m_messages.last().toMap().value("text").toString();
    setStatus(tr("Ready"));
}

void Backend::setStatus(const QString &status) {
    if (status == m_status)
        return;
    m_status = status;
    emit statusChanged();
}
