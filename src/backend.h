#pragma once

#include <QProcess>
#include <QJsonObject>
#include <QStringList>
#include <QVariantList>

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString agent READ agent NOTIFY agentChanged)
    Q_PROPERTY(QString projectPath READ projectPath WRITE setProjectPath NOTIFY projectPathChanged)
    Q_PROPERTY(QVariantList messages READ messages NOTIFY messagesChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(bool agentAvailable READ agentAvailable NOTIFY agentChanged)
    Q_PROPERTY(bool canEdit READ canEdit WRITE setCanEdit NOTIFY canEditChanged)

public:
    explicit Backend(QObject *parent = nullptr);
    ~Backend() override;

    QString agent() const { return m_agent; }
    QString projectPath() const { return m_projectPath; }
    QVariantList messages() const { return m_messages; }
    bool busy() const { return m_process.state() != QProcess::NotRunning; }
    QString status() const { return m_status; }
    bool agentAvailable() const { return (m_agent == "codex" || m_agent == "claude") && m_agentAvailable; }
    bool canEdit() const { return m_canEdit; }

    void setProjectPath(const QString &path);
    void setCanEdit(bool canEdit);

    Q_INVOKABLE void sendMessage(const QString &message);
    Q_INVOKABLE void stop();
    Q_INVOKABLE void clearConversation();
    Q_INVOKABLE void refreshAgent();

signals:
    void agentChanged();
    void projectPathChanged();
    void messagesChanged();
    void busyChanged();
    void statusChanged();
    void canEditChanged();

private slots:
    void readOutput();
    void readError();
    void processFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void agentProbeFinished(int exitCode, QProcess::ExitStatus exitStatus);

private:
    void appendMessage(const QString &role, const QString &text);
    void setStatus(const QString &status);
    void parseEventLine(const QByteArray &line);
    void parseClaudeEvent(const QJsonObject &event);
    void showAssistantText(const QString &text, const QString &separator);
    void failActivity(const QString &text);
    QString agentName() const;
    QString textFromAgentItem(const QJsonObject &item) const;
    QString promptFor(const QString &message) const;

    QProcess m_process;
    QProcess m_agentProbe;
    QString m_agent;
    QString m_projectPath;
    QString m_status;
    QString m_stderr;
    QVariantList m_messages;
    QStringList m_conversation;
    QByteArray m_stdoutBuffer;
    bool m_activityMessage = false;
    bool m_agentAvailable = false;
    bool m_canEdit = false;
    bool m_stopped = false;
};
