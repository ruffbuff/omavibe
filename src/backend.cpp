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
            setStatus(tr("Could not start Codex: %1").arg(m_process.errorString()));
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
    else if (m_agent != "codex")
        setStatus(tr("Detected %1; this first version uses Codex").arg(m_agent));
    else
        setStatus(tr("Connected to Codex through Omarchy"));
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
                                    : tr("This first version supports Codex; Omarchy selected %1").arg(m_agent));
        return;
    }

    appendMessage("user", trimmed);
    m_conversation << "User: " + trimmed;
    appendMessage("activity", tr("Working…"));
    m_activityMessage = true;
    setStatus(tr("Thinking with Codex…"));

    QStringList arguments {"exec", "--json", "--ephemeral", "--sandbox", "read-only", "--skip-git-repo-check",
                           "--cd", m_projectPath, promptFor(trimmed)};
    m_process.setWorkingDirectory(m_projectPath);
    m_process.start("codex", arguments);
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
    const QString type = event.value("type").toString();
    const QJsonObject item = event.value("item").toObject();
    QString text;
    if (type == "item.completed" || type == "item.updated" || type == "item_completed")
        text = textFromAgentItem(item);
    if (text.isEmpty() && type == "message")
        text = event.value("text").toString();
    if (!text.isEmpty()) {
        if (m_activityMessage && !m_messages.isEmpty()) {
            QVariantMap activity = m_messages.last().toMap();
            activity["role"] = "assistant";
            activity["text"] = text;
            m_messages.last() = activity;
            m_activityMessage = false;
            emit messagesChanged();
        } else if (!m_messages.isEmpty() && m_messages.last().toMap().value("role") == "assistant") {
            QVariantMap last = m_messages.last().toMap();
            last["text"] = last.value("text").toString() + text;
            m_messages.last() = last;
            emit messagesChanged();
        } else {
            appendMessage("assistant", text);
        }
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

void Backend::readError() {
    const QString error = QString::fromLocal8Bit(m_process.readAllStandardError()).trimmed();
    if (!error.isEmpty()) {
        setStatus(error.split('\n').constLast().trimmed());
        if (m_activityMessage) {
            QVariantMap activity = m_messages.last().toMap();
            activity["role"] = "error";
            activity["text"] = error;
            m_messages.last() = activity;
            m_activityMessage = false;
            emit messagesChanged();
        }
    }
}

void Backend::processFinished(int exitCode, QProcess::ExitStatus exitStatus) {
    readOutput();
    if (!m_stdoutBuffer.trimmed().isEmpty()) {
        parseEventLine(m_stdoutBuffer);
        m_stdoutBuffer.clear();
    }
    if (exitStatus != QProcess::NormalExit || exitCode != 0) {
        if (m_activityMessage && !m_messages.isEmpty()) {
            QVariantMap activity = m_messages.last().toMap();
            activity["role"] = "error";
            activity["text"] = tr("Codex finished with an error (%1)").arg(exitCode);
            m_messages.last() = activity;
            m_activityMessage = false;
            emit messagesChanged();
        }
        setStatus(tr("Codex finished with an error (%1)").arg(exitCode));
        return;
    }
    if (m_activityMessage && !m_messages.isEmpty()) {
        QVariantMap activity = m_messages.last().toMap();
        activity["role"] = "error";
        activity["text"] = tr("Codex returned no message");
        m_messages.last() = activity;
        m_activityMessage = false;
        emit messagesChanged();
    }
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
