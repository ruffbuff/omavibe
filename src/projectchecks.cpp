#include "projectchecks.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>

#include <functional>

namespace {

QString output(QProcess *process) {
    return QString::fromUtf8(process->readAllStandardOutput()) + QString::fromUtf8(process->readAllStandardError());
}

} // namespace

ProjectChecks::ProjectChecks(QObject *parent) : QObject(parent) {}

ProjectChecks::~ProjectChecks() {
    cancel();
}

QStringList ProjectChecks::lintProblems(const QString &text) {
    QStringList problems;
    for (const QString &line : text.split('\n', Qt::SkipEmptyParts)) {
        const QString trimmed = line.trimmed();
        if (!(trimmed.startsWith("Warning:") || trimmed.startsWith("Error:")))
            continue;
        // Omarchy's starter gets this one and it works.
        if (trimmed.contains("\"layoutDirection\""))
            continue;
        problems << trimmed;
    }
    return problems;
}

QString ProjectChecks::tail(const QString &text, int count) {
    const QStringList all = text.trimmed().split('\n');
    return all.mid(qMax(0, all.size() - count)).join('\n').trimmed();
}

void ProjectChecks::add(const QString &name, bool ok, const QString &detail, const QString &image) {
    m_results.append(QVariantMap{{"name", name}, {"ok", ok}, {"detail", detail}, {"image", image}});
}

void ProjectChecks::start(const QString &kind, const QString &dir, const QString &name) {
    if (m_running)
        return;
    m_dir = dir;
    m_name = name;
    m_results.clear();
    m_running = true;
    emit runningChanged();
    if (kind == "app")
        startApp();
    else
        startFiles(kind);
}

void ProjectChecks::cancel() {
    if (!m_running)
        return;
    // Finished handlers of the processes below must not report a result.
    m_running = false;
    if (m_step) {
        m_step->disconnect(this);
        m_step->kill();
        m_step->waitForFinished(500);
        m_step.reset();
    }
    for (Look &look : m_looks) {
        if (look.process) {
            look.process->disconnect(this);
            look.process->kill();
            look.process->waitForFinished(500);
        }
    }
    m_looks.clear();
    emit runningChanged();
}

void ProjectChecks::done() {
    if (!m_running)
        return;
    m_running = false;
    m_step.reset();
    m_looks.clear();
    emit runningChanged();
    emit finished(m_results);
}

// One command at a time, with a limit on how long it may take.
static void runStep(ProjectChecks *owner, std::unique_ptr<QProcess> &slot, const QString &program,
                    const QStringList &arguments, const QString &dir, int seconds,
                    std::function<void(int, QProcess::ExitStatus, const QString &)> then) {
    slot = std::make_unique<QProcess>();
    QProcess *process = slot.get();
    process->setWorkingDirectory(dir);
    process->setProcessChannelMode(QProcess::MergedChannels);
    auto *limit = new QTimer(process);
    limit->setSingleShot(true);
    QObject::connect(limit, &QTimer::timeout, process, [process] { process->kill(); });
    QObject::connect(process, &QProcess::errorOccurred, owner, [process, then](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            then(-1, QProcess::CrashExit, process->errorString());
    });
    QObject::connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), owner,
                     [process, then](int code, QProcess::ExitStatus status) {
                         then(code, status, QString::fromUtf8(process->readAll()));
                     });
    limit->start(seconds * 1000);
    process->start(program, arguments);
    process->closeWriteChannel();
}

void ProjectChecks::startApp() {
    emit progress(tr("Checking the QML"));
    QStringList arguments{"--unqualified", "disable"};
    for (const QString &file : QDir(m_dir + "/src").entryList({"*.qml"}, QDir::Files, QDir::Name))
        arguments << "src/" + file;
    const QString lint = qEnvironmentVariable("OMAVIBE_QMLLINT", "/usr/lib/qt6/bin/qmllint");
    auto next = [this](int, QProcess::ExitStatus, const QString &text) {
        if (!m_running)
            return;
        const QStringList problems = lintProblems(text);
        add(tr("QML lint"), problems.isEmpty(), tail(problems.join('\n'), 12));
        runTests();
    };
    if (arguments.size() == 2 || !QFileInfo(lint).isExecutable()) {
        // Nothing to lint, or no linter: that is not the app's fault.
        QTimer::singleShot(0, this, [this, next] { next(0, QProcess::NormalExit, {}); });
        return;
    }
    runStep(this, m_step, lint, arguments, m_dir, 120, next);
}

void ProjectChecks::runTests() {
    if (!QFileInfo(m_dir + "/bin/test").isExecutable()) {
        add(tr("Tests"), false, tr("bin/test is missing"));
        done();
        return;
    }
    emit progress(tr("Running the tests"));
    runStep(this, m_step, "bin/test", {}, m_dir, 600, [this](int code, QProcess::ExitStatus status, const QString &text) {
        if (!m_running)
            return;
        const bool ok = status == QProcess::NormalExit && code == 0;
        add(tr("Tests"), ok, ok ? QString() : tail(text, 30));
        // How it looks means little while it does not build or pass.
        if (ok)
            startLooks();
        else
            done();
    });
}

void ProjectChecks::startLooks() {
    if (!QFileInfo(m_dir + "/build/" + m_name).isExecutable()) {
        add(tr("Look"), false, tr("There is no build/%1 to look at").arg(m_name));
        done();
        return;
    }
    emit progress(tr("Looking at the window"));
    m_step.reset();
    // The default look, then what the Omarchy guide asks to see: a light
    // theme, a language with longer words, and a right-to-left one.
    const struct {
        QString name;
        QStringList options;
    } variants[] = {{tr("Look"), {}},
                    {tr("Light theme"), {"--theme", "catppuccin-latte"}},
                    {tr("Danish"), {"--language", "da"}},
                    {tr("Arabic"), {"--language", "ar"}}};
    m_looks.clear();
    m_looks.reserve(4);
    for (const auto &variant : variants) {
        Look look;
        look.name = variant.name;
        look.options = variant.options;
        m_looks.push_back(std::move(look));
    }
    m_looksLeft = int(m_looks.size());
    for (size_t i = 0; i < m_looks.size(); ++i) {
        Look &look = m_looks[i];
        look.process = std::make_unique<QProcess>();
        QProcess *process = look.process.get();
        process->setWorkingDirectory(m_dir);
        process->setProcessChannelMode(QProcess::MergedChannels);
        auto *limit = new QTimer(process);
        limit->setSingleShot(true);
        connect(limit, &QTimer::timeout, process, [process] { process->kill(); });
        connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
                [this, i, process](int code, QProcess::ExitStatus status) {
                    if (!m_running)
                        return;
                    const QString text = QString::fromUtf8(process->readAll());
                    static const QRegularExpression shot("/tmp/look-[A-Za-z0-9_-]+\\.png");
                    const auto match = shot.match(text);
                    const bool ok = status == QProcess::NormalExit && code == 0 && match.hasMatch();
                    // What the app printed while drawing itself is the clue to
                    // what is wrong.
                    m_looks[i].detail = ok ? QString() : tail(text, 8);
                    m_looks[i].image = match.hasMatch() ? match.captured() : QString();
                    m_looks[i].process.release()->deleteLater();
                    if (--m_looksLeft > 0)
                        return;
                    for (const Look &finished : m_looks) {
                        add(finished.name, finished.detail.isEmpty(), finished.detail, finished.image);
                    }
                    done();
                });
        limit->start(120 * 1000);
        QStringList arguments{"agent", "look", "app"};
        arguments << look.options << "--" << "./build/" + m_name;
        process->start("omarchy", arguments);
        process->closeWriteChannel();
    }
}

// A web app or a game: it is a few files, so the check is that they are all
// there and the script parses.
void ProjectChecks::startFiles(const QString &kind) {
    emit progress(tr("Checking the files"));
    QStringList missing;
    QStringList wanted{"index.html"};
    if (kind == "webapp")
        wanted << "icon.svg" << "install.sh";
    for (const QString &file : std::as_const(wanted))
        if (QFileInfo(m_dir + "/" + file).size() == 0)
            missing << file;
    if (!missing.isEmpty()) {
        add(tr("Files"), false, tr("Missing or empty: %1").arg(missing.join(", ")));
        QTimer::singleShot(0, this, [this] { done(); });
        return;
    }
    // A game is one file with its script inline; a web app has app.js beside it.
    QString script;
    const QString node = QStandardPaths::findExecutable("node");
    if (kind == "webapp" && QFileInfo::exists(m_dir + "/app.js") && !node.isEmpty())
        script = m_dir + "/app.js";
    if (script.isEmpty()) {
        add(tr("Files"), true, {});
        QTimer::singleShot(0, this, [this] { done(); });
        return;
    }
    runStep(this, m_step, node, {"--check", script}, m_dir, 30, [this](int code, QProcess::ExitStatus status, const QString &text) {
        if (!m_running)
            return;
        const bool ok = status == QProcess::NormalExit && code == 0;
        add(tr("Files"), ok, ok ? QString() : tail(text, 8));
        done();
    });
}
