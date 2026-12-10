#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUuid>
#include <QtTest>

#include "backend.h"
#include "asciifield.h"
#include "backgrounds.h"
#include "migration.h"
#include "markdown.h"
#include "projectchecks.h"
#include "theme.h"
#include "translator.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

// The window's item with this objectName. What a Repeater, ListView or Loader
// makes isn't a QObject child of the window, so findChild never finds it; walk
// the items instead. Popups aren't items: find those with findChild.
QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

// A hyprctl that answers with response.json beside it and counts its calls.
QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

// Every text the sources hand to qsTr() or tr(), and whether a call passes it
// a count. It walks the code a token at a time, so a string never hides a
// comment or the other way round, C++'s adjacent literals join, and QML's
// single quotes count. A text that isn't a literal can't be in a catalog.
QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                // The arguments after the text, to the call's closing parenthesis.
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

} // namespace

class OmavibeTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        QQuickStyle::setStyle("Material");
        // The remembered workspace goes to a test location, never the user's.
        QStandardPaths::setTestModeEnabled(true);
    }
    // Each test starts without a remembered workspace, model or effort.
    // Conversations and screenshots go to a folder of the test's own.
    void init() {
        QSettings().clear();
        qputenv("OMAVIBE_DATA", m_data.path().toLocal8Bit());
        QDir(m_data.path()).removeRecursively();
    }

    void backendStartsWithProjectAndNoConversation() {
        Backend backend;
        QVERIFY(!backend.projectPath().isEmpty());
        QVERIFY(backend.messages().isEmpty());
        QVERIFY(!backend.busy());
    }

    void backendDisplaysCodexAgentMessage() {
        QTemporaryDir dir;
        const QString defaultAgent = dir.filePath("omarchy-default-agent");
        const QString codex = dir.filePath("codex");
        QVERIFY(write(defaultAgent, "#!/bin/sh\nprintf 'codex\\n'\n"));
        QVERIFY(write(codex,
                      "#!/bin/sh\nprintf '%s\\n' '\"type\":\"item.completed\",\"item\":{\"type\":\"AgentMessage\",\"content\":[{\"type\":\"Text\",\"text\":\"Hello from fake Codex\"}]}' | sed 's/^/{/; s/$/}/'\n"));
        QVERIFY(QFile::setPermissions(defaultAgent, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QVERIFY(QFile::setPermissions(codex, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

        const QByteArray oldPath = qgetenv("PATH");
        qputenv("PATH", dir.path().toLocal8Bit() + ":" + oldPath);
        {
            Backend backend;
            QTRY_VERIFY_WITH_TIMEOUT(backend.agentAvailable(), 3000);
            backend.sendMessage("Say hello");
            QTRY_VERIFY_WITH_TIMEOUT(!backend.busy(), 3000);
            QCOMPARE(backend.messages().size(), 2);
            QCOMPARE(backend.messages().last().toMap().value("text").toString(), QString("Hello from fake Codex"));
        }
        qputenv("PATH", oldPath);
    }

    void backendTalksToClaudeAndPicksTheMode() {
        QTemporaryDir dir;
        const QString defaultAgent = dir.filePath("omarchy-default-agent");
        const QString claude = dir.filePath("claude");
        QVERIFY(write(defaultAgent, "#!/bin/sh\nprintf 'claude\\n'\n"));
        // Echoes its arguments to a file, then answers in two text blocks.
        QVERIFY(write(claude, "#!/bin/sh\necho \"$@\" > '" + dir.filePath("args").toUtf8()
                                  + "'\necho '{\"type\":\"system\",\"subtype\":\"init\"}'\n"
                                    "echo '{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"One\"},"
                                    "{\"type\":\"tool_use\",\"name\":\"Write\"},{\"type\":\"text\",\"text\":\"Two\"}]}}'\n"
                                    "echo '{\"type\":\"result\",\"is_error\":false,\"result\":\"Two\"}'\n"));
        QVERIFY(QFile::setPermissions(defaultAgent, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QVERIFY(QFile::setPermissions(claude, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

        const QByteArray oldPath = qgetenv("PATH");
        qputenv("PATH", dir.path().toLocal8Bit() + ":" + oldPath);
        {
            Backend backend;
            QTRY_VERIFY_WITH_TIMEOUT(backend.agentAvailable(), 3000);
            QVERIFY(!backend.canEdit());
            backend.sendMessage("Plan it");
            QTRY_VERIFY_WITH_TIMEOUT(!backend.busy(), 3000);
            // Text, a step, then more text: the step splits the answer in two.
            QCOMPARE(backend.messages().size(), 4);
            QCOMPARE(backend.messages().at(2).toMap().value("role").toString(), QString("step"));
            QCOMPARE(backend.messages().last().toMap().value("text").toString(), QString("Two"));
            QFile args(dir.filePath("args"));
            QVERIFY(args.open(QIODevice::ReadOnly));
            const QByteArray plan = args.readAll();
            QVERIFY(plan.contains("--permission-mode plan"));
            // Read-only run: no command is pre-approved, and Claude is briefed.
            QVERIFY(!plan.contains("--allowedTools"));
            QVERIFY(plan.contains("--append-system-prompt"));
            QVERIFY(plan.contains("Omavibe briefing"));
            args.close();

            // The model and effort chosen go to the agent, and are remembered.
            QVERIFY(backend.models().size() >= 5);
            QCOMPARE(backend.modelName(), QString("Default model"));
            backend.setModel("sonnet");
            backend.setEffort("high");
            backend.setModel("nonsense");
            QCOMPARE(backend.model(), QString("sonnet"));
            backend.sendMessage("Again");
            QTRY_VERIFY_WITH_TIMEOUT(!backend.busy(), 3000);
            QVERIFY(args.open(QIODevice::ReadOnly));
            const QByteArray chosen = args.readAll();
            QVERIFY(chosen.contains("--model sonnet"));
            QVERIFY(chosen.contains("--effort high"));
            args.close();

            backend.setCanEdit(true);
            backend.sendMessage("Build it");
            QTRY_VERIFY_WITH_TIMEOUT(!backend.busy(), 3000);
            QVERIFY(args.open(QIODevice::ReadOnly));
            const QByteArray edit = args.readAll();
            QVERIFY(edit.contains("--permission-mode acceptEdits"));
            QVERIFY(edit.contains("--allowedTools"));
            // It may build, but not install: that is the launcher button's job.
            QVERIFY(edit.contains("Bash(cmake --build:*)"));
            QVERIFY(!edit.contains("Bash(cmake:*)"));
        }
        qputenv("PATH", oldPath);
    }

    // Talks to the real agents on this machine, so it runs only on request:
    // OMAVIBE_LIVE=1 bin/test -V
    void realAgentsAnswer_data() {
        QTest::addColumn<QString>("agent");
        QTest::newRow("codex") << "codex";
        QTest::newRow("claude") << "claude";
    }
    void realAgentsAnswer() {
        if (qEnvironmentVariableIsEmpty("OMAVIBE_LIVE"))
            QSKIP("Set OMAVIBE_LIVE=1 to talk to the real agents");
        QFETCH(QString, agent);
        if (QStandardPaths::findExecutable(agent).isEmpty())
            QSKIP("Agent is not installed");
        QTemporaryDir dir;
        QVERIFY(write(dir.filePath("omarchy-default-agent"), "#!/bin/sh\nprintf '" + agent.toUtf8() + "\\n'\n"));
        QVERIFY(QFile::setPermissions(dir.filePath("omarchy-default-agent"),
                                      QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        const QByteArray oldPath = qgetenv("PATH");
        qputenv("PATH", dir.path().toLocal8Bit() + ":" + oldPath);
        {
            Backend backend;
            QTRY_VERIFY_WITH_TIMEOUT(backend.agentAvailable(), 5000);
            backend.setProjectPath(dir.path());
            backend.sendMessage("Reply with exactly the word: pong");
            QTRY_VERIFY_WITH_TIMEOUT(!backend.busy(), 120000);
            const QVariantMap last = backend.messages().last().toMap();
            QCOMPARE(last.value("role").toString(), QString("assistant"));
            QVERIFY2(last.value("text").toString().contains("pong", Qt::CaseInsensitive),
                     qPrintable(last.value("text").toString()));
        }
        qputenv("PATH", oldPath);
    }

    void claudeStreamsItsAnswerAndShowsItsScreenshots() {
        QTemporaryDir dir;
        QVERIFY(write(dir.filePath("shot.png"), "png"));
        // The screenshot has to be where `omarchy agent look` puts it.
        const QString shot = "/tmp/look-omavibetest.png";
        QVERIFY(write(shot, "png"));
        QVERIFY(write(dir.filePath("omarchy-default-agent"), "#!/bin/sh\nprintf 'claude\\n'\n"));
        QVERIFY(write(dir.filePath("claude"),
                      "#!/bin/sh\n"
                      "echo '{\"type\":\"system\",\"subtype\":\"init\",\"model\":\"claude-opus-5-6[1m]\"}'\n"
                      "echo '{\"type\":\"stream_event\",\"event\":{\"type\":\"content_block_start\",\"content_block\":{\"type\":\"text\"}}}'\n"
                      "echo '{\"type\":\"stream_event\",\"event\":{\"type\":\"content_block_delta\",\"delta\":{\"type\":\"text_delta\",\"text\":\"Hel\"}}}'\n"
                      "echo '{\"type\":\"stream_event\",\"event\":{\"type\":\"content_block_delta\",\"delta\":{\"type\":\"text_delta\",\"text\":\"lo\"}}}'\n"
                      "sleep 0.4\n"
                      "echo '{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"Hello\"}]}}'\n"
                      "echo '{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"tool_use\",\"name\":\"Read\",\"input\":{\"file_path\":\"" + shot.toUtf8() + "\"}}]}}'\n"));
        for (const char *name : {"omarchy-default-agent", "claude"})
            QVERIFY(QFile::setPermissions(dir.filePath(name), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        const QByteArray oldPath = qgetenv("PATH");
        qputenv("PATH", dir.path().toLocal8Bit() + ":" + oldPath);
        {
            Backend backend;
            QTRY_VERIFY_WITH_TIMEOUT(backend.agentAvailable(), 3000);
            backend.setProjectPath(dir.path());
            backend.sendMessage("Hi");
            // The text is there while the run is still going.
            QTRY_COMPARE_WITH_TIMEOUT(backend.liveText(), QString("Hello"), 3000);
            QVERIFY(backend.busy());
            QTRY_VERIFY_WITH_TIMEOUT(!backend.busy(), 3000);
            QVERIFY(backend.liveText().isEmpty());
            // The streamed text became one message, not two.
            int answers = 0, images = 0;
            QString image;
            for (const QVariant &message : backend.messages()) {
                answers += message.toMap().value("role") == "assistant";
                if (message.toMap().value("role") == "image") {
                    ++images;
                    image = message.toMap().value("text").toString();
                }
            }
            QCOMPARE(answers, 1);
            QCOMPARE(images, 1);
            // Claude said which model it was, and the button says so.
            QCOMPARE(backend.modelName(), QString("Opus 5.6"));
            QVERIFY(QFile::exists(image));
            QVERIFY(image.startsWith(m_data.path()));
        }
        QFile::remove(shot);
        qputenv("PATH", oldPath);
    }

    void conversationsAreKeptOpenedAndDeleted() {
        QTemporaryDir dir;
        QVERIFY(write(dir.filePath("omarchy-default-agent"), "#!/bin/sh\nprintf 'codex\\n'\n"));
        QVERIFY(write(dir.filePath("codex"),
                      "#!/bin/sh\n"
                      "echo '{\"type\":\"item.completed\",\"item\":{\"type\":\"agent_message\",\"text\":\"Done\"}}'\n"));
        for (const char *name : {"omarchy-default-agent", "codex"})
            QVERIFY(QFile::setPermissions(dir.filePath(name), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        const QByteArray oldPath = qgetenv("PATH");
        qputenv("PATH", dir.path().toLocal8Bit() + ":" + oldPath);
        QString id;
        {
            Backend backend;
            QVERIFY(backend.sessions().isEmpty());
            QTRY_VERIFY_WITH_TIMEOUT(backend.agentAvailable(), 3000);
            backend.setProjectPath(dir.path());
            backend.sendMessage("Make me a timer");
            QTRY_VERIFY_WITH_TIMEOUT(!backend.busy(), 3000);
            QCOMPARE(backend.sessions().size(), 1);
            id = backend.sessionId();
            QCOMPARE(backend.sessions().first().toMap().value("title").toString(), QString("Make me a timer"));
            // A name the person gave is kept, even as the conversation goes on.
            backend.renameSession(id, "  The timer  ");
            QCOMPARE(backend.sessions().first().toMap().value("title").toString(), QString("The timer"));
            backend.renameSession(id, "   ");
            QCOMPARE(backend.sessions().first().toMap().value("title").toString(), QString("The timer"));
            // Clearing starts a new conversation; the old one stays.
            backend.clearConversation();
            QVERIFY(backend.messages().isEmpty());
            QCOMPARE(backend.sessions().size(), 1);
        }
        {
            // A new run of the app finds it, and opening it brings the chat back.
            Backend backend;
            QCOMPARE(backend.sessions().size(), 1);
            backend.openSession(id);
            QCOMPARE(backend.messages().size(), 2);
            QCOMPARE(backend.messages().first().toMap().value("text").toString(), QString("Make me a timer"));
            QCOMPARE(backend.projectPath(), dir.path());
            QTRY_VERIFY_WITH_TIMEOUT(backend.agentAvailable(), 3000);
            // It carries on from where it was: the agent is told what was said.
            backend.sendMessage("Now a stopwatch");
            QTRY_VERIFY_WITH_TIMEOUT(!backend.busy(), 3000);
            QCOMPARE(backend.sessions().size(), 1);
            QCOMPARE(backend.messages().size(), 4);
            QCOMPARE(backend.sessions().first().toMap().value("title").toString(), QString("The timer"));
            backend.deleteSession(id);
            QVERIFY(backend.sessions().isEmpty());
        }
        qputenv("PATH", oldPath);
    }

    void briefingTeachesOmarchyUpFront() {
        Backend backend;
        const QString text = backend.briefing();
        QVERIFY(!text.contains("{{"));
        QVERIFY(text.contains(backend.projectPath()));
        // The three kinds of build, each with the command that starts it.
        QVERIFY(text.contains("omarchy-make-app/scaffold"));
        QVERIFY(text.contains("omarchy webapp install"));
        QVERIFY(text.contains("Game Vibes"));
        QVERIFY(text.contains("read-only"));
        backend.setCanEdit(true);
        QVERIFY(backend.briefing().contains("you can edit files"));
    }

    void backendShowsWhatCodexDoes() {
        QTemporaryDir dir;
        QVERIFY(write(dir.filePath("omarchy-default-agent"), "#!/bin/sh\nprintf 'codex\\n'\n"));
        QVERIFY(write(dir.filePath("codex"),
                      "#!/bin/sh\n"
                      "echo '{\"type\":\"item.started\",\"item\":{\"type\":\"command_execution\",\"command\":\"/usr/bin/bash -lc \\\"ls -l\\\"\"}}'\n"
                      "echo '{\"type\":\"item.started\",\"item\":{\"type\":\"file_change\",\"changes\":[{\"path\":\"" + dir.path().toUtf8()
                          + "/b.txt\",\"kind\":\"add\"}]}}'\n"
                            "echo '{\"type\":\"item.completed\",\"item\":{\"type\":\"agent_message\",\"text\":\"Done\"}}'\n"));
        for (const char *name : {"omarchy-default-agent", "codex"})
            QVERIFY(QFile::setPermissions(dir.filePath(name), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        const QByteArray oldPath = qgetenv("PATH");
        qputenv("PATH", dir.path().toLocal8Bit() + ":" + oldPath);
        {
            Backend backend;
            QTRY_VERIFY_WITH_TIMEOUT(backend.agentAvailable(), 3000);
            backend.setProjectPath(dir.path());
            backend.sendMessage("Go");
            QVERIFY(!backend.activity().isEmpty());
            QTRY_VERIFY_WITH_TIMEOUT(!backend.busy(), 3000);
            QVERIFY(backend.activity().isEmpty());
            const QVariantList messages = backend.messages();
            QCOMPARE(messages.size(), 4);
            // The wrapper codex puts around a command is not shown, and a path
            // inside the workspace is shown relative to it.
            QCOMPARE(messages.at(1).toMap().value("text").toString(), QString("Running ls -l"));
            QCOMPARE(messages.at(2).toMap().value("text").toString(), QString("Writing b.txt"));
            QCOMPARE(messages.at(3).toMap().value("text").toString(), QString("Done"));
        }
        qputenv("PATH", oldPath);
    }

    // Sends OMAVIBE_LIVE_PROMPT to the real agent, which may edit files in a
    // temp workspace, and prints every step it takes:
    // OMAVIBE_LIVE_AGENT=claude OMAVIBE_LIVE_PROMPT="..." bin/test -V
    void realAgentBuildsSomething() {
        const QString agent = qEnvironmentVariable("OMAVIBE_LIVE_AGENT");
        const QString prompt = qEnvironmentVariable("OMAVIBE_LIVE_PROMPT");
        if (agent.isEmpty() || prompt.isEmpty())
            QSKIP("Set OMAVIBE_LIVE_AGENT and OMAVIBE_LIVE_PROMPT to run this");
        QTemporaryDir dir, workspace;
        workspace.setAutoRemove(false);
        QVERIFY(write(dir.filePath("omarchy-default-agent"), "#!/bin/sh\nprintf '" + agent.toUtf8() + "\\n'\n"));
        QVERIFY(QFile::setPermissions(dir.filePath("omarchy-default-agent"),
                                      QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        qputenv("PATH", dir.path().toLocal8Bit() + ":" + qgetenv("PATH"));
        Backend backend;
        QTRY_VERIFY_WITH_TIMEOUT(backend.agentAvailable(), 5000);
        backend.setProjectPath(workspace.path());
        backend.setCanEdit(true);
        // OMAVIBE_LIVE_KIND (app, webapp, game, ...), OMAVIBE_LIVE_MODEL and
        // OMAVIBE_LIVE_EFFORT choose what the chips and the model menu would.
        backend.setKind(qEnvironmentVariable("OMAVIBE_LIVE_KIND"));
        backend.setModel(qEnvironmentVariable("OMAVIBE_LIVE_MODEL"));
        backend.setEffort(qEnvironmentVariable("OMAVIBE_LIVE_EFFORT"));
        qInfo() << "workspace:" << workspace.path() << "kind:" << backend.kind() << "model:" << backend.model()
                << "effort:" << backend.effort();
        QElapsedTimer wall;
        wall.start();
        int seen = 0;
        connect(&backend, &Backend::messagesChanged, &backend, [&] {
            const QVariantList all = backend.messages();
            for (; seen < all.size(); ++seen)
                qInfo().noquote() << all.at(seen).toMap().value("role").toString() << "|"
                                  << all.at(seen).toMap().value("text").toString().left(300);
        });
        backend.sendMessage(prompt);
        QTRY_VERIFY_WITH_TIMEOUT(!backend.busy(), 900000);
        qInfo() << "status:" << backend.status() << "wall ms:" << wall.elapsed();
    }

    void markdownSplitsOutFencedCode() {
        Markdown markdown;
        const QVariantList parts = markdown.blocks("Run:\n\n```bash\nbin/test\n```\n\nDone.\n```\nunfinished");
        QCOMPARE(parts.size(), 4);
        QCOMPARE(parts.at(0).toMap().value("text").toString(), QString("Run:"));
        QVERIFY(parts.at(1).toMap().value("code").toBool());
        QCOMPARE(parts.at(1).toMap().value("language").toString(), QString("bash"));
        QCOMPARE(parts.at(1).toMap().value("text").toString(), QString("bin/test"));
        QVERIFY(!parts.at(2).toMap().value("code").toBool());
        // A fence still open is code being written, and is shown as code.
        QVERIFY(parts.at(3).toMap().value("code").toBool());
    }

    void backendFindsWhatTheAgentBuilt() {
        QTemporaryDir dir, workspace;
        QVERIFY(QDir(workspace.path()).mkpath("tally"));
        QVERIFY(write(workspace.filePath("tally/install.sh"), "name=\"tally\"; title=\"Tally\"; port=8744\n"));
        QVERIFY(write(dir.filePath("omarchy-default-agent"), "#!/bin/sh\nprintf 'claude\\n'\n"));
        QVERIFY(write(dir.filePath("claude"),
                      "#!/bin/sh\necho '{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"tool_use\",\"name\":\"Write\","
                      "\"input\":{\"file_path\":\"" + workspace.filePath("tally/install.sh").toUtf8()
                          + "\"}},{\"type\":\"text\",\"text\":\"Built\"}]}}'\n"));
        for (const char *name : {"omarchy-default-agent", "claude"})
            QVERIFY(QFile::setPermissions(dir.filePath(name), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        const QByteArray oldPath = qgetenv("PATH");
        qputenv("PATH", dir.path().toLocal8Bit() + ":" + oldPath);
        {
            Backend backend;
            QTRY_VERIFY_WITH_TIMEOUT(backend.agentAvailable(), 3000);
            backend.setProjectPath(workspace.path());
            QVERIFY(backend.artifact().isEmpty());
            backend.sendMessage("Build it");
            QTRY_VERIFY_WITH_TIMEOUT(!backend.busy(), 3000);
            const QVariantMap artifact = backend.artifact();
            QCOMPARE(artifact.value("kind").toString(), QString("webapp"));
            QCOMPARE(artifact.value("port").toString(), QString("8744"));
            QCOMPARE(artifact.value("dir").toString(), workspace.filePath("tally"));
            QVERIFY(artifact.value("label").toString().contains("Tally"));
            backend.clearConversation();
            QVERIFY(backend.artifact().isEmpty());
        }
        qputenv("PATH", oldPath);
    }

    void codexModelsComeFromItsCache() {
        QTemporaryDir dir, home;
        QVERIFY(write(dir.filePath("omarchy-default-agent"), "#!/bin/sh\nprintf 'codex\\n'\n"));
        QVERIFY(QFile::setPermissions(dir.filePath("omarchy-default-agent"),
                                      QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QVERIFY(write(home.filePath("config.toml"), "model = \"gpt-x\"\n[features]\nhooks = true\n"));
        QVERIFY(write(home.filePath("models_cache.json"),
                      "{\"models\":[{\"slug\":\"gpt-x\",\"display_name\":\"GPT-X\",\"description\":\"Fast\",\"visibility\":\"list\","
                      "\"supported_reasoning_levels\":[{\"effort\":\"low\"},{\"effort\":\"high\"}]},"
                      "{\"slug\":\"hidden\",\"display_name\":\"Hidden\",\"visibility\":\"hide\"}]}"));
        const QByteArray oldPath = qgetenv("PATH");
        qputenv("PATH", dir.path().toLocal8Bit() + ":" + oldPath);
        qputenv("CODEX_HOME", home.path().toLocal8Bit());
        {
            Backend backend;
            QTRY_VERIFY_WITH_TIMEOUT(backend.agentAvailable(), 3000);
            // The agent's own choice, then what the cache lists, without what it hides.
            QCOMPARE(backend.models().size(), 2);
            QVERIFY(backend.models().first().toMap().value("description").toString().contains("gpt-x"));
            QCOMPARE(backend.models().last().toMap().value("name").toString(), QString("GPT-X"));
            backend.setModel("gpt-x");
            QCOMPARE(backend.efforts(), (QStringList{"low", "high"}));
            backend.setEffort("max"); // not one this model has
            QVERIFY(backend.effort().isEmpty());
            backend.setEffort("high");
            QCOMPARE(backend.effort(), QString("high"));
        }
        qunsetenv("CODEX_HOME");
        qputenv("PATH", oldPath);
    }

    void backgroundsAreChosenAndRemembered() {
        {
            Backgrounds backgrounds;
            QCOMPARE(backgrounds.entries().size(), 4);
            // Out of the box the first one is shown, and moves.
            QCOMPARE(backgrounds.current(), QString("moon"));
            QVERIFY(backgrounds.always());
            backgrounds.setCurrent("nonsense");
            QCOMPARE(backgrounds.current(), QString("moon"));
            backgrounds.setCurrent("vortex");
            backgrounds.setAlways(false);
        }
        {
            Backgrounds again;
            QCOMPARE(again.current(), QString("vortex"));
            QVERIFY(!again.always());
            // Choosing none is remembered as none, not as "never chose".
            again.setCurrent("");
        }
        QVERIFY(Backgrounds().current().isEmpty());
    }

    void asciiScenesDrawSomethingThatMoves() {
        for (const QString scene : {"moon", "vortex", "rain", "waves"}) {
            int glyphs = 0, changed = 0;
            for (int row = 0; row < 40; ++row) {
                for (int column = 0; column < 70; ++column) {
                    const double x = column / 40.0, y = row / 40.0;
                    const auto now = AsciiField::sample(scene, x, y, 1.75, 0);
                    const auto later = AsciiField::sample(scene, x, y, 1.75, 2.5);
                    QVERIFY(now.level >= 0 && now.level <= 1);
                    QVERIFY(now.glyph >= ' ' && now.glyph < 127);
                    glyphs += now.glyph != ' ';
                    changed += now.glyph != later.glyph;
                }
            }
            QVERIFY2(glyphs > 100, qPrintable(scene));
            QVERIFY2(changed > 20, qPrintable(scene));
        }
        QCOMPARE(AsciiField::sample("none", 0.5, 0.5, 1.5, 0).glyph, ' ');
    }

    void whatTheOldNameKeptMovesToTheNewOne() {
        QTemporaryDir home;
        const QString config = home.path() + "/config", data = home.path() + "/data";
        QVERIFY(QDir().mkpath(config + "/Unknown Organization"));
        QVERIFY(write(config + "/Unknown Organization/omachat.conf", "[General]\nworkspace=/x\n"));
        QVERIFY(QDir().mkpath(data + "/omachat/history"));
        QVERIFY(write(data + "/omachat/history/a.json", "{\"messages\":[{\"text\":\"" + data.toUtf8() + "/omachat/shots/1.png\"}]}"));
        Migration::fromOmachat(config, data);
        QVERIFY(QFile::exists(config + "/omavibe/omavibe.conf"));
        QVERIFY(!QFile::exists(config + "/Unknown Organization/omachat.conf"));
        QVERIFY(!QDir(data + "/omachat").exists());
        QFile moved(data + "/omavibe/history/a.json");
        QVERIFY(moved.open(QIODevice::ReadOnly));
        const QByteArray text = moved.readAll();
        QVERIFY(text.contains("/omavibe/shots/1.png"));
        QVERIFY(!text.contains("omachat"));
        // Doing it again, or with nothing to move, changes nothing.
        Migration::fromOmachat(config, data);
        QVERIFY(QFile::exists(data + "/omavibe/history/a.json"));
    }

    void modelNamesAreTheRealOnes() {
        QCOMPARE(Backend::prettyModelId("claude-sonnet-5-5"), QString("Sonnet 5.5"));
        QCOMPARE(Backend::prettyModelId("claude-opus-5-5[1m]"), QString("Opus 5.5"));
        QCOMPARE(Backend::prettyModelId("claude-opus-4-1-20250805"), QString("Opus 4.1"));
        QCOMPARE(Backend::prettyModelId("claude-fable-5-2"), QString("Fable 5.2"));
    }

    void sidebarIsRememberedAndKeptInRange() {
        {
            Backend backend;
            QVERIFY(backend.sidebarOpen());
            QCOMPARE(backend.sidebarWidth(), 236);
            backend.setSidebarWidth(300);
            backend.setSidebarWidth(5000);
            QCOMPARE(backend.sidebarWidth(), 420);
            backend.setSidebarWidth(10);
            QCOMPARE(backend.sidebarWidth(), 180);
            backend.setSidebarWidth(300);
            backend.setSidebarOpen(false);
        }
        Backend again;
        QVERIFY(!again.sidebarOpen());
        QCOMPARE(again.sidebarWidth(), 300);
    }

    void zoomIsSteppedClampedAndRemembered() {
        {
            Backend backend;
            QCOMPARE(backend.zoom(), 1.0);
            backend.zoomBy(2);
            QCOMPARE(backend.zoom(), 1.2);
            backend.zoomBy(50);
            QCOMPARE(backend.zoom(), 1.8);
            backend.zoomBy(-50);
            QCOMPARE(backend.zoom(), 0.7);
            backend.zoomBy(3);
            QCOMPARE(backend.zoom(), 1.0);
            backend.zoomBy(-1);
        }
        Backend again;
        QCOMPARE(again.zoom(), 0.9);
        again.resetZoom();
        QCOMPARE(again.zoom(), 1.0);
    }

    void themesComeFromOmarchy() {
        QTemporaryDir dir;
        QVERIFY(write(dir.filePath("omarchy"),
                      "#!/bin/sh\n"
                      "case \"$1 $2\" in\n"
                      "  'theme list') printf 'Catppuccin\\nGruvbox\\n' ;;\n"
                      "  'theme current') printf 'Gruvbox\\n' ;;\n"
                      "  'theme set') printf '%s\\n' \"$3\" > '" + dir.filePath("set").toUtf8() + "' ;;\n"
                      "esac\n"));
        QVERIFY(QFile::setPermissions(dir.filePath("omarchy"), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        const QByteArray oldPath = qgetenv("PATH");
        qputenv("PATH", dir.path().toLocal8Bit() + ":" + oldPath);
        {
            Backend backend;
            QVERIFY(backend.themes().isEmpty());
            backend.refreshThemes();
            QTRY_COMPARE_WITH_TIMEOUT(backend.themes(), (QStringList{"Catppuccin", "Gruvbox"}), 3000);
            QTRY_COMPARE_WITH_TIMEOUT(backend.currentTheme(), QString("Gruvbox"), 3000);
            backend.setTheme("Catppuccin");
            QCOMPARE(backend.currentTheme(), QString("Catppuccin"));
            QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(dir.filePath("set")), 3000);
            QFile set(dir.filePath("set"));
            QVERIFY(set.open(QIODevice::ReadOnly));
            QCOMPARE(set.readAll().trimmed(), QByteArray("Catppuccin"));
        }
        qputenv("PATH", oldPath);
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeTintsFromTheBackgroundTowardAColor() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.filePath("theme/colors.toml"), "background = \"#000000\"\nforeground = \"#ffffff\"\n"));
        Theme theme(dir.path());
        QCOMPARE(theme.tint(QColor("#ffffff"), 0).name(), QString("#000000"));
        QCOMPARE(theme.tint(QColor("#ffffff"), 1).name(), QString("#ffffff"));
        QCOMPARE(theme.tint(QColor("#ffffff"), 0.5).name(), QString("#808080"));
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        // The fake Hyprland lives outside the theme directory, whose changes
        // the Theme also follows.
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        if (!events.listen("omavibe-events-" + QUuid::createUuid().toString(QUuid::Id128)))
            QSKIP("The test environment does not permit a local event socket");

        // Once on start, and once more when the event socket connects.
        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        // Events arrive in pieces; only a whole configreloaded line counts.
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void themeReachesHyprlandOnceItListens() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        const QString socketName = "omavibe-events-" + QUuid::createUuid().toString(QUuid::Id128);
        Theme theme(dir.path(), nullptr, command, socketName);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        if (!events.listen(socketName))
            QSKIP("The test environment does not permit a local event socket");
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        // Before the first pick there is no ~/.config/omarchy to watch.
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        // An untranslated counted string falls back to English, with English rules.
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        // en.json is what translators work from: every text the sources
        // translate is in it, as itself or, when counted, as its English
        // plural forms, and nothing else is.
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        // A catalog may lack a string (it shows in English meanwhile), but what
        // it has translates something in en.json, with the same placeholders,
        // and a counted string has every form its language uses.
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            // Some languages reach a form only at a million ("many" in French).
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    // A form other than "other" may say its number in words.
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void windowLoadsAndAnswersTheKeyboard() {
        // A temp language and theme, so the test never depends on the desktop's.
        QTemporaryDir dir;
        // A web app the fake agent "writes", so the launch button has something to start.
        QTemporaryDir workspace;
        QVERIFY(QDir(workspace.path()).mkpath("tally"));
        QVERIFY(write(workspace.filePath("tally/install.sh"), "title=\"Tally\"; port=8744\n"));
        // A fake agent that answers in Markdown, so the chat can be driven.
        QVERIFY(write(dir.filePath("omarchy-default-agent"), "#!/bin/sh\nprintf 'claude\\n'\n"));
        QVERIFY(write(dir.filePath("claude"),
                      "#!/bin/sh\necho '{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":"
                      "\"I will scaffold it first.\"},{\"type\":\"tool_use\",\"name\":\"Bash\",\"input\":{\"command\":\"mkdir tally\"}},"
                      "{\"type\":\"tool_use\",\"name\":\"Read\",\"input\":{\"file_path\":\"src/main.cpp\"}},"
                      "{\"type\":\"tool_use\",\"name\":\"Write\",\"input\":{\"file_path\":\"" + workspace.filePath("tally/install.sh").toUtf8()
                          + "\"}}]}}'\n"
                      "sleep " + QByteArray(qEnvironmentVariableIsSet("OMAVIBE_TEST_SHOT_BUSY") ? "3" : "0") + "\n"
                      + (qEnvironmentVariableIsSet("OMAVIBE_TEST_ANSWER")
                             ? "cat '" + qgetenv("OMAVIBE_TEST_ANSWER") + "'\n"
                             : QByteArray("echo '{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":"
                                          "\"## Plan\\n\\n- **Scaffold** the app\\n- Run `bin/test`\"}]}}'\n"))));
        for (const char *name : {"omarchy-default-agent", "claude"})
            QVERIFY(QFile::setPermissions(dir.filePath(name), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        const QByteArray oldPath = qgetenv("PATH");
        qputenv("PATH", dir.path().toLocal8Bit() + ":" + oldPath);
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        Backend backend;
        // Outlives the engine: QML runs delayed calls into it while it is torn down.
        Markdown markdown;
        // No videos in the test, so Qt Multimedia is never started.
        AsciiField::registerType();
        Backgrounds backgrounds;

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("markdown", &markdown);
        engine.rootContext()->setContextProperty("backgrounds", &backgrounds);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        // The sidebar holds the way to a new conversation and to the settings.
        auto *sidebar = window->findChild<QQuickItem *>("sidebar");
        QVERIFY(sidebar);
        auto *settingsNav = window->findChild<QQuickItem *>("settingsNav");
        QVERIFY(settingsNav);
        QVERIFY(window->findChild<QQuickItem *>("newConversation"));
        QTest::mouseClick(window, Qt::LeftButton, {}, settingsNav->mapToScene(QPointF(20, 10)).toPoint());
        QTRY_COMPARE(window->property("page").toInt(), 1);
        QTest::mouseClick(window, Qt::LeftButton, {}, settingsNav->mapToScene(QPointF(20, 10)).toPoint());
        QTRY_COMPARE(window->property("page").toInt(), 0);

        // Clicking bare window takes the keyboard off the field.
        auto *input = window->findChild<QQuickItem *>("messageField");
        QVERIFY(input);
        input->forceActiveFocus();
        QTRY_VERIFY(input->hasActiveFocus());
        QTest::mouseClick(window, Qt::LeftButton, {}, QPoint(window->width() - 30, window->height() / 2));
        QTRY_VERIFY(!input->hasActiveFocus());
        // Zoom with the keys, and full screen with F11.
        QTest::keyClick(window, Qt::Key_Equal, Qt::ControlModifier);
        QTRY_COMPARE(backend.zoom(), 1.1);
        QTest::keyClick(window, Qt::Key_0, Qt::ControlModifier);
        QTRY_COMPARE(backend.zoom(), 1.0);
        QTest::keyClick(window, Qt::Key_F11);
        QTRY_COMPARE(window->visibility(), QWindow::FullScreen);
        QTest::keyClick(window, Qt::Key_F11);
        QTRY_COMPARE(window->visibility(), QWindow::Windowed);
        input->forceActiveFocus();

        auto *help = window->findChild<QObject *>("help");
        QTest::keyClick(window, Qt::Key_F1);
        QTRY_VERIFY(help->property("opened").toBool());
        // A Material popup animates out: `opened` drops at once, `visible` after.
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!help->property("visible").toBool());

        // Enter sends, Shift+Enter only starts a new line.
        QTRY_VERIFY_WITH_TIMEOUT(backend.agentAvailable(), 3000);
        backend.setProjectPath(workspace.path());
        auto *field = window->findChild<QObject *>("messageField");
        QVERIFY(field);
        field->setProperty("focus", true);
        for (const char c : QByteArray("Make an app"))
            QTest::keyClick(window, c);
        QTest::keyClick(window, Qt::Key_Return, Qt::ShiftModifier);
        if (const QString shot = qEnvironmentVariable("OMAVIBE_TEST_SHOT_TYPING"); !shot.isEmpty())
            window->grabWindow().save(shot);
        QVERIFY(backend.messages().isEmpty());
        for (const char c : QByteArray("now"))
            QTest::keyClick(window, c);
        QTest::keyClick(window, Qt::Key_Return);
        if (const QString shot = qEnvironmentVariable("OMAVIBE_TEST_SHOT_BUSY"); !shot.isEmpty()) {
            QTest::qWait(1800);
            window->grabWindow().save(shot);
        }
        QTRY_VERIFY_WITH_TIMEOUT(!backend.busy() && backend.messages().last().toMap().value("role") == "assistant", 6000);
        QCOMPARE(backend.messages().first().toMap().value("text").toString(), QString("Make an app\nnow"));
        // The question, the text, three steps, and the answer after them.
        QCOMPARE(backend.messages().size(), 6);
        QVERIFY(field->property("text").toString().isEmpty());
        // What it built gets a button that starts it.
        auto *bar = window->findChild<QObject *>("artifactBar");
        QTRY_VERIFY(bar && bar->property("visible").toBool());
        auto *launch = window->findChild<QObject *>("launchButton");
        QVERIFY(launch && launch->property("text").toString().contains("Tally"));
        if (const QString shot = qEnvironmentVariable("OMAVIBE_TEST_SHOT"); !shot.isEmpty()) {
            QTest::qWait(700); // the composer slides down and the greeting fades
            window->grabWindow().save(shot);
        }

        // A conversation that was checked: the card of results and the chosen kind.
        if (const QString shot = qEnvironmentVariable("OMAVIBE_TEST_SHOT_CHECKS"); !shot.isEmpty()) {
            QJsonObject saved{{"id", "20260101-000000000"}, {"title", "Tally"}, {"kind", "app"},
                              {"messages", QJsonArray{QJsonObject{{"role", "user"}, {"text", "Make a tally counter"}},
                                                      QJsonObject{{"role", "assistant"}, {"text", "Built it in ~/Work/tally."}},
                                                      QJsonObject{{"role", "check"},
                                                                  {"text", "ok\tQML lint\nok\tTests\nok\tLook\nfail\tDanish\tThe label is cut off in Danish\nok\tArabic"}}}}};
            QDir().mkpath(m_data.filePath("history"));
            QVERIFY(write(m_data.filePath("history/20260101-000000000.json"), QJsonDocument(saved).toJson()));
            backend.refreshAgent();
            QTest::qWait(300);
            backend.openSession("20260101-000000000");
            QTest::qWait(500);
            window->grabWindow().save(shot);
        }

        // The settings hold the workspace: Ctrl+, opens them, Esc goes back.
        QTest::keyClick(window, Qt::Key_Comma, Qt::ControlModifier);
        QTRY_COMPARE(window->property("page").toInt(), 1);
        if (const QString shot = qEnvironmentVariable("OMAVIBE_TEST_SHOT_SETTINGS"); !shot.isEmpty())
            window->grabWindow().save(shot);
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_COMPARE(window->property("page").toInt(), 0);

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
        qputenv("PATH", oldPath);
    }

    void briefingFollowsTheChosenKind() {
        Backend backend;
        const QString everything = backend.briefing();
        backend.setKind("webapp");
        const QString web = backend.briefing();
        QVERIFY(!web.contains("{{"));
        QVERIFY(web.contains("omarchy webapp install"));
        QVERIFY(web.contains("How to work"));
        // The other kinds are left out: a shorter briefing, and no question about which.
        QVERIFY(!web.contains("omarchy-make-app/scaffold"));
        QVERIFY(!web.contains("Game Vibes"));
        QVERIFY(web.size() < everything.size() * 0.7);
        backend.setKind("theme");
        QVERIFY(backend.briefing().contains("omarchy-make-theme/SKILL.md"));
        backend.setKind("nonsense");
        QCOMPARE(backend.kind(), QString());
        QCOMPARE(backend.briefing(), everything);
    }

    void qmllintProblemsIgnoreTheKnownOne() {
        const QString text = "Warning: src/Main.qml:3:1: Member \"layoutDirection\" not found on type \"QQmlApplication\" [missing-property]\n"
                             "   code\n   ^^^\n"
                             "Warning: src/Main.qml:9:5: Property \"padding\" not found on type \"Rectangle\" [missing-property]\n"
                             "Error: src/B.qml:1:1: Syntax error\n";
        const QStringList problems = ProjectChecks::lintProblems(text);
        QCOMPARE(problems.size(), 2);
        QVERIFY(problems.first().contains("padding"));
        QVERIFY(ProjectChecks::lintProblems("").isEmpty());
        QCOMPARE(ProjectChecks::tail("a\nb\nc\nd", 2), QString("c\nd"));
    }

    void projectChecksRunTheAppsChecks() {
        QTemporaryDir tools, project;
        QVERIFY(QDir(project.path()).mkpath("src"));
        QVERIFY(QDir(project.path()).mkpath("bin"));
        QVERIFY(QDir(project.path()).mkpath("build"));
        QVERIFY(write(project.filePath("src/Main.qml"), "import QtQuick\nItem {}\n"));
        QVERIFY(write(project.filePath("build/tally"), "#!/bin/sh\n"));
        QVERIFY(write(project.filePath("bin/test"), "#!/bin/sh\nexit 0\n"));
        // qmllint is told by the environment, and `omarchy agent look` is on the PATH.
        QVERIFY(write(tools.filePath("qmllint"), "#!/bin/sh\necho \"Warning: src/Main.qml:2:1: fake problem\"\n"));
        QVERIFY(write(tools.filePath("omarchy"), "#!/bin/sh\necho \"/tmp/look-test1234.png\"\n"));
        for (const QString &file : {tools.filePath("qmllint"), tools.filePath("omarchy"), project.filePath("build/tally"),
                                    project.filePath("bin/test")})
            QVERIFY(QFile::setPermissions(file, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        const QByteArray oldPath = qgetenv("PATH");
        qputenv("PATH", tools.path().toLocal8Bit() + ":" + oldPath);
        qputenv("OMAVIBE_QMLLINT", tools.filePath("qmllint").toLocal8Bit());

        auto runChecks = [&]() {
            ProjectChecks checks;
            QSignalSpy finished(&checks, &ProjectChecks::finished);
            checks.start("app", project.path(), "tally");
            return std::pair<QVariantList, bool>{finished.wait(20000) ? finished.first().first().toList() : QVariantList(),
                                                 checks.running()};
        };
        // A lint problem is a failed check, and the tests and looks still run.
        auto [results, running] = runChecks();
        QVERIFY(!running);
        QCOMPARE(results.size(), 6); // lint, tests, and four looks
        QCOMPARE(results.at(0).toMap().value("ok").toBool(), false);
        QVERIFY(results.at(0).toMap().value("detail").toString().contains("fake problem"));
        QVERIFY(results.at(1).toMap().value("ok").toBool());
        for (int i = 2; i < 6; ++i) {
            QVERIFY(results.at(i).toMap().value("ok").toBool());
            QCOMPARE(results.at(i).toMap().value("image").toString(), QString("/tmp/look-test1234.png"));
        }

        // Failing tests end the run: how it looks means little until they pass.
        QVERIFY(write(tools.filePath("qmllint"), "#!/bin/sh\n"));
        QVERIFY(write(project.filePath("bin/test"), "#!/bin/sh\necho 'FAIL: 1 test'\nexit 1\n"));
        std::tie(results, running) = runChecks();
        QCOMPARE(results.size(), 2);
        QVERIFY(results.at(0).toMap().value("ok").toBool());
        QCOMPARE(results.at(1).toMap().value("ok").toBool(), false);
        QVERIFY(results.at(1).toMap().value("detail").toString().contains("FAIL: 1 test"));

        qunsetenv("OMAVIBE_QMLLINT");
        qputenv("PATH", oldPath);
    }

    void backendChecksWhatItBuiltAndSendsFailuresBack() {
        QTemporaryDir dir, workspace;
        // A web app without its index.html: the check fails every time.
        QVERIFY(QDir(workspace.path()).mkpath("tally"));
        QVERIFY(write(workspace.filePath("tally/install.sh"), "name=\"tally\"; title=\"Tally\"; port=8744\n"));
        QVERIFY(write(dir.filePath("omarchy-default-agent"), "#!/bin/sh\nprintf 'claude\\n'\n"));
        QVERIFY(write(dir.filePath("claude"),
                      "#!/bin/sh\necho run >> \"" + dir.filePath("runs").toUtf8() + "\"\n"
                      "echo '{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"tool_use\",\"name\":\"Write\","
                      "\"input\":{\"file_path\":\"" + workspace.filePath("tally/install.sh").toUtf8()
                          + "\"}},{\"type\":\"text\",\"text\":\"Built\"}]}}'\n"));
        for (const char *name : {"omarchy-default-agent", "claude"})
            QVERIFY(QFile::setPermissions(dir.filePath(name), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        const QByteArray oldPath = qgetenv("PATH");
        qputenv("PATH", dir.path().toLocal8Bit() + ":" + oldPath);
        {
            Backend backend;
            QTRY_VERIFY_WITH_TIMEOUT(backend.agentAvailable(), 3000);
            backend.setProjectPath(workspace.path());
            backend.setKind("webapp");
            backend.setCanEdit(true);
            backend.sendMessage("Build it");
            // The agent runs, is checked, is told what failed, twice, and then it is left to the person.
            QTRY_VERIFY_WITH_TIMEOUT(lines(dir.filePath("runs")) == 3 && !backend.busy(), 20000);
            int users = 0, cards = 0;
            for (const QVariant &message : backend.messages()) {
                users += message.toMap().value("role") == "user";
                cards += message.toMap().value("role") == "check";
            }
            QCOMPARE(users, 1);
            QCOMPARE(cards, 3);
            QVERIFY(backend.status().contains("problems"));
            // The kind is kept with the conversation.
            const QString id = backend.sessionId();
            backend.clearConversation();
            QCOMPARE(backend.kind(), QString());
            backend.openSession(id);
            QCOMPARE(backend.kind(), QString("webapp"));
        }
        qputenv("PATH", oldPath);
    }

    void anAppGoesIntoTheLauncherFromItsButton() {
        QTemporaryDir dir, workspace;
        QVERIFY(QDir(workspace.path()).mkpath("tally/build"));
        QVERIFY(write(workspace.filePath("tally/CMakeLists.txt"), "project(tally LANGUAGES CXX)\n"));
        QVERIFY(write(workspace.filePath("tally/build/tally"), "#!/bin/sh\n"));
        QVERIFY(write(dir.filePath("omarchy-default-agent"), "#!/bin/sh\nprintf 'claude\\n'\n"));
        QVERIFY(write(dir.filePath("claude"),
                      "#!/bin/sh\necho '{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"tool_use\",\"name\":\"Write\","
                      "\"input\":{\"file_path\":\"" + workspace.filePath("tally/CMakeLists.txt").toUtf8()
                          + "\"}},{\"type\":\"text\",\"text\":\"Built\"}]}}'\n"));
        QVERIFY(write(dir.filePath("cmake"), "#!/bin/sh\necho \"$PWD $@\" > \"" + dir.filePath("cmake-args").toUtf8() + "\"\n"));
        for (const char *name : {"omarchy-default-agent", "claude", "cmake"})
            QVERIFY(QFile::setPermissions(dir.filePath(name), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QVERIFY(QFile::setPermissions(workspace.filePath("tally/build/tally"), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        const QByteArray oldPath = qgetenv("PATH");
        qputenv("PATH", dir.path().toLocal8Bit() + ":" + oldPath);
        {
            Backend backend;
            QTRY_VERIFY_WITH_TIMEOUT(backend.agentAvailable(), 3000);
            backend.setProjectPath(workspace.path());
            backend.sendMessage("Build it");
            QTRY_VERIFY_WITH_TIMEOUT(!backend.busy(), 3000);
            QCOMPARE(backend.artifact().value("kind").toString(), QString("app"));
            backend.installToLauncher();
            QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(dir.filePath("cmake-args")), 3000);
            QFile args(dir.filePath("cmake-args"));
            QVERIFY(args.open(QIODevice::ReadOnly));
            const QString line = QString::fromUtf8(args.readAll());
            QVERIFY(line.contains(workspace.filePath("tally")));
            QVERIFY(line.contains("--install build --prefix " + QDir::homePath() + "/.local"));
            QTRY_VERIFY_WITH_TIMEOUT(backend.status().contains("app launcher"), 3000);
        }
        qputenv("PATH", oldPath);
    }

    void briefingTellsTheAgentWhenTheGuideChanged() {
        QTemporaryDir home;
        QVERIFY(QDir(home.path()).mkpath(".agents/skills/omarchy-make-app"));
        const QByteArray oldHome = qgetenv("HOME");
        qputenv("HOME", home.path().toLocal8Bit());
        {
            // A guide this briefing was not written from.
            QVERIFY(write(home.filePath(".agents/skills/omarchy-make-app/SKILL.md"), "A newer guide\n"));
            Backend backend;
            QVERIFY(backend.skillChanged());
            QVERIFY(backend.briefing().contains("The guide changed"));
            backend.setKind("app");
            QVERIFY(backend.briefing().contains("Omarchy conventions"));
            backend.setKind("game");
            QVERIFY(!backend.briefing().contains("The guide changed"));
        }
        // No guide installed: nothing to disagree with.
        QVERIFY(QFile::remove(home.filePath(".agents/skills/omarchy-make-app/SKILL.md")));
        {
            Backend backend;
            QVERIFY(!backend.skillChanged());
            QVERIFY(!backend.briefing().contains("The guide changed"));
        }
        qputenv("HOME", oldHome);
    }

    // The page check with a stand-in browser that prints what Chrome prints.
    void projectChecksOpenAWebPage() {
        QTemporaryDir tools, project;
        QVERIFY(write(project.filePath("index.html"), "<html><body><button>1</button></body></html>"));
        QVERIFY(write(project.filePath("icon.svg"), "<svg/>"));
        QVERIFY(write(project.filePath("install.sh"), "title=\"X\"\n"));
        QVERIFY(write(project.filePath("app.js"), "var a = 1;\n"));
        // It writes the screenshot it is asked for, and the log is chosen by a file.
        QVERIFY(write(tools.filePath("browser"),
                      "#!/bin/sh\nfor a in \"$@\"; do case \"$a\" in --screenshot=*) : > \"${a#--screenshot=}\";; esac; done\n"
                      "cat \"" + tools.filePath("log").toUtf8() + "\"\n"));
        QVERIFY(QFile::setPermissions(tools.filePath("browser"), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        qputenv("OMAVIBE_BROWSER", tools.filePath("browser").toLocal8Bit());
        auto run = [&](const QString &log) {
            QVERIFY(write(tools.filePath("log"), log.toUtf8()));
            ProjectChecks checks;
            QSignalSpy finished(&checks, &ProjectChecks::finished);
            checks.start("webapp", project.path(), "x");
            QVERIFY(finished.wait(20000));
            m_pageResults = finished.first().first().toList();
        };
        run("[1:1:INFO:CONSOLE:9] \"OMAVIBE_SMOKE buttons=1 changed=true\", source: file:///x (9)\n");
        QCOMPARE(m_pageResults.size(), 3); // files, light, dark
        for (const QVariant &result : std::as_const(m_pageResults))
            QVERIFY(result.toMap().value("ok").toBool());
        QVERIFY(m_pageResults.at(1).toMap().value("image").toString().startsWith("/tmp/look-page"));
        // The page itself is not touched by the check.
        QVERIFY(!QFile(project.filePath("index.html")).readAll().contains("OMAVIBE"));

        run("[1:1:ERROR:CONSOLE:12] \"Uncaught ReferenceError: foo is not defined\", source: file:///x (12)\n");
        QCOMPARE(m_pageResults.at(1).toMap().value("ok").toBool(), false);
        QVERIFY(m_pageResults.at(1).toMap().value("detail").toString().contains("foo is not defined"));

        // No browser on the machine: the page is not checked, and that is not a failure.
        qputenv("OMAVIBE_BROWSER", "/nonexistent");
        run("");
        QCOMPARE(m_pageResults.size(), 1);
        qunsetenv("OMAVIBE_BROWSER");
    }

    // The real Chrome, when there is one: a working page passes, a throwing one does not.
    void realBrowserChecksAPage() {
        if (ProjectChecks::findBrowser().isEmpty())
            QSKIP("No Chrome or Chromium here");
        QTemporaryDir project;
        QVERIFY(write(project.filePath("index.html"),
                      "<html><body><button id=b>1</button><script src=app.js></script></body></html>"));
        QVERIFY(write(project.filePath("icon.svg"), "<svg xmlns='http://www.w3.org/2000/svg'/>"));
        QVERIFY(write(project.filePath("install.sh"), "title=\"X\"\n"));
        QVERIFY(write(project.filePath("app.js"), "document.getElementById('b').onclick=function(){this.textContent='2'};\n"));
        auto run = [&]() {
            ProjectChecks checks;
            QSignalSpy finished(&checks, &ProjectChecks::finished);
            checks.start("webapp", project.path(), "x");
            return finished.wait(60000) ? finished.first().first().toList() : QVariantList();
        };
        QVariantList results = run();
        QCOMPARE(results.size(), 3);
        for (const QVariant &result : std::as_const(results))
            QVERIFY2(result.toMap().value("ok").toBool(), qPrintable(result.toMap().value("detail").toString()));
        QVERIFY(QFileInfo(results.at(1).toMap().value("image").toString()).size() > 100);
        QVERIFY(write(project.filePath("app.js"), "document.getElementById('b').onclick=function(){nothing.here()};\n"));
        results = run();
        QCOMPARE(results.at(1).toMap().value("ok").toBool(), false);
        QVERIFY(results.at(1).toMap().value("detail").toString().contains("nothing"));
    }

    // Runs the checks on a project that already exists and prints the results:
    // OMAVIBE_CHECK_DIR=<dir> OMAVIBE_CHECK_KIND=webapp OMAVIBE_CHECK_NAME=<name> bin/test -V
    void checksAnExistingProject() {
        const QString dir = qEnvironmentVariable("OMAVIBE_CHECK_DIR");
        if (dir.isEmpty())
            QSKIP("Set OMAVIBE_CHECK_DIR (and OMAVIBE_CHECK_KIND, OMAVIBE_CHECK_NAME) to run this");
        ProjectChecks checks;
        QSignalSpy finished(&checks, &ProjectChecks::finished);
        checks.start(qEnvironmentVariable("OMAVIBE_CHECK_KIND", "webapp"), dir, qEnvironmentVariable("OMAVIBE_CHECK_NAME"));
        QVERIFY(finished.wait(900000));
        for (const QVariant &entry : finished.first().first().toList()) {
            const QVariantMap result = entry.toMap();
            qInfo().noquote() << (result.value("ok").toBool() ? "ok  " : "FAIL") << result.value("name").toString() << "|"
                              << result.value("image").toString() << "|" << result.value("detail").toString().left(200);
        }
    }

private:
    QTemporaryDir m_data;
    QVariantList m_pageResults;
};

QTEST_MAIN(OmavibeTests)
#include "omavibe_tests.moc"
