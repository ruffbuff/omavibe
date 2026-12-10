#pragma once

#include <QElapsedTimer>
#include <QSet>
#include <QTimer>
#include <QProcess>
#include <QJsonObject>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

#include "folderpicker.h"
#include "projectchecks.h"

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString agent READ agent NOTIFY agentChanged)
    Q_PROPERTY(QString projectPath READ projectPath WRITE setProjectPath NOTIFY projectPathChanged)
    Q_PROPERTY(QVariantList messages READ messages NOTIFY messagesChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    // What the agent is doing right now ("Reading src/main.cpp"); empty when idle.
    Q_PROPERTY(QString activity READ activity NOTIFY activityChanged)
    Q_PROPERTY(bool agentAvailable READ agentAvailable NOTIFY agentChanged)
    Q_PROPERTY(bool canEdit READ canEdit WRITE setCanEdit NOTIFY canEditChanged)
    // The last thing the agent built, and how to start it: {kind, title, dir, label}.
    // Empty when it has built nothing.
    Q_PROPERTY(QVariantMap artifact READ artifact NOTIFY artifactChanged)
    // The models this agent offers, {id, name, description}, the agent's own
    // choice first; the one in use, its name for the window, and its effort.
    Q_PROPERTY(QVariantList models READ models NOTIFY modelsChanged)
    Q_PROPERTY(QString model READ model WRITE setModel NOTIFY modelChanged)
    Q_PROPERTY(QString modelName READ modelName NOTIFY modelChanged)
    Q_PROPERTY(QStringList efforts READ efforts NOTIFY modelChanged)
    Q_PROPERTY(QString effort READ effort WRITE setEffort NOTIFY modelChanged)
    // The answer as it is being written, before it is a message of its own.
    // Whether the sidebar is shown and how wide it is: remembered between runs.
    Q_PROPERTY(bool sidebarOpen READ sidebarOpen WRITE setSidebarOpen NOTIFY sidebarChanged)
    Q_PROPERTY(int sidebarWidth READ sidebarWidth WRITE setSidebarWidth NOTIFY sidebarChanged)
    // The interface scale, 1 being the desktop's size; remembered.
    Q_PROPERTY(qreal zoom READ zoom WRITE setZoom NOTIFY zoomChanged)
    // The Omarchy themes on offer and the one in use (names as Omarchy lists them).
    Q_PROPERTY(QStringList themes READ themes NOTIFY themesChanged)
    Q_PROPERTY(QString currentTheme READ currentTheme NOTIFY themesChanged)
    // What the person chose to build: "app", "webapp", "game", "theme", "plugin",
    // or empty to let the agent decide. It picks the part of the briefing the
    // agent gets, and is kept with the conversation.
    Q_PROPERTY(QString kind READ kind WRITE setKind NOTIFY kindChanged)
    Q_PROPERTY(QString liveText READ liveText NOTIFY liveTextChanged)
    // Earlier conversations, newest first: {id, title, updated, workspace}.
    Q_PROPERTY(QVariantList sessions READ sessions NOTIFY sessionsChanged)
    // The conversation being kept; empty until the first message.
    Q_PROPERTY(QString sessionId READ sessionId NOTIFY sessionsChanged)

public:
    explicit Backend(QObject *parent = nullptr);
    ~Backend() override;

    QString agent() const { return m_agent; }
    QString projectPath() const { return m_projectPath; }
    QVariantList messages() const { return m_messages; }
    bool busy() const { return m_process.state() != QProcess::NotRunning || m_checks.running(); }
    QString status() const { return m_status; }
    QString activity() const { return m_activity; }
    bool agentAvailable() const { return (m_agent == "codex" || m_agent == "claude") && m_agentAvailable; }
    bool canEdit() const { return m_canEdit; }
    QVariantMap artifact() const { return m_artifact; }
    QVariantList models() const { return m_models; }
    QString model() const { return m_model; }
    QString modelName() const;
    QStringList efforts() const;
    QString effort() const { return m_effort; }
    QString liveText() const { return m_live; }
    qreal zoom() const { return m_zoom; }
    void setZoom(qreal zoom);
    QStringList themes() const { return m_themes; }
    QString currentTheme() const { return m_currentTheme; }
    bool sidebarOpen() const { return m_sidebarOpen; }
    int sidebarWidth() const { return m_sidebarWidth; }
    void setSidebarOpen(bool open);
    void setSidebarWidth(int width);
    // "claude-sonnet-5-5[1m]" as a person writes it: "Sonnet 5.5".
    static QString prettyModelId(const QString &id);
    QVariantList sessions() const { return m_sessions; }
    QString sessionId() const { return m_sessionId; }

    void setProjectPath(const QString &path);
    void setCanEdit(bool canEdit);
    void setModel(const QString &id);
    QString kind() const { return m_kind; }
    void setKind(const QString &kind);
    void setEffort(const QString &effort);

    // What the agent is told before the first message: Omarchy's way of
    // building apps, so it starts work instead of looking for documentation.
    QString briefing() const;
    // True when Omarchy's app guide is not the one the briefing was written from.
    bool skillChanged() const;

    Q_INVOKABLE void sendMessage(const QString &message);
    Q_INVOKABLE void stop();
    Q_INVOKABLE void clearConversation();
    Q_INVOKABLE void refreshAgent();
    Q_INVOKABLE void chooseFolder();
    Q_INVOKABLE void launchArtifact();
    Q_INVOKABLE void showArtifactFolder();
    // Puts a native app in the app launcher (cmake --install into ~/.local).
    Q_INVOKABLE void installToLauncher();
    Q_INVOKABLE void openSession(const QString &id);
    Q_INVOKABLE void deleteSession(const QString &id);
    Q_INVOKABLE void zoomBy(int steps);
    Q_INVOKABLE void resetZoom();
    Q_INVOKABLE void refreshThemes();
    Q_INVOKABLE void setTheme(const QString &name);
    Q_INVOKABLE void nextWallpaper();
    Q_INVOKABLE void renameSession(const QString &id, const QString &title);

signals:
    void agentChanged();
    void projectPathChanged();
    void messagesChanged();
    void busyChanged();
    void statusChanged();
    void activityChanged();
    void canEditChanged();
    void artifactChanged();
    void modelsChanged();
    void modelChanged();
    void liveTextChanged();
    void sessionsChanged();
    void sidebarChanged();
    void zoomChanged();
    void themesChanged();
    void kindChanged();

private slots:
    void readOutput();
    void readError();
    void processFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void agentProbeFinished(int exitCode, QProcess::ExitStatus exitStatus);

private:
    void appendMessage(const QString &role, const QString &text);
    QString dataDirectory() const;
    void noteScreenshots(const QString &text);
    void commitLive();
    void run(const QString &message, bool visible);
    void startChecks();
    void checksFinished(const QVariantList &results);
    void saveSession();
    void loadSessions();
    void learnModel(const QString &id);
    void setStatus(const QString &status);
    void setActivity(const QString &activity);
    void noteTouched(const QString &path);
    void loadModels();
    void detectArtifact();
    void openArtifact();
    void addStep(const QString &text);
    void showAssistantText(const QString &text);
    void parseEventLine(const QByteArray &line);
    void parseCodexEvent(const QJsonObject &event);
    void parseClaudeEvent(const QJsonObject &event);
    QString textFromAgentItem(const QJsonObject &item) const;
    QString describeClaudeTool(const QString &name, const QJsonObject &input) const;
    QString shown(const QString &path) const;
    QString skillsDirectory() const;
    QString promptFor(const QString &message) const;
    QString agentName() const;
    QStringList claudeAllowedTools() const;

    QProcess m_process;
    QProcess m_agentProbe;
    QProcess m_installer;
    QProcess m_launcher;
    ProjectChecks m_checks;
    QString m_kind;
    int m_autoFixes = 0;
    FolderPicker m_picker;
    QStringList m_touched;
    QVariantMap m_artifact;
    QVariantList m_models;
    QString m_model;
    QString m_effort;
    QString m_agent;
    QString m_projectPath;
    QString m_status;
    QString m_activity;
    QString m_stderr;
    QString m_answer;
    QVariantList m_messages;
    QStringList m_conversation;
    QByteArray m_stdoutBuffer;
    QElapsedTimer m_runTime;
    bool m_agentAvailable = false;
    bool m_canEdit = false;
    bool m_stopped = false;
    QString m_live;
    int m_streamedBlocks = 0;
    QTimer m_liveTimer;
    QString m_sessionId;
    QString m_defaultName;
    qreal m_zoom = 1.0;
    QStringList m_themes;
    QString m_currentTheme;
    QProcess m_themeList;
    QProcess m_themeCurrent;
    QProcess m_themeSet;
    bool m_sidebarOpen = true;
    int m_sidebarWidth = 236;
    // A name the person gave the conversation; empty while it is named after its first message.
    QString m_sessionTitle;
    QVariantList m_sessions;
    QSet<QString> m_shots;
};
