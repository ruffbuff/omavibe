#include "projectchecks.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QDirIterator>
#include <QStandardPaths>
#include <QUrl>
#include <QUuid>
#include <QTimer>

#include <functional>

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
        QTimer::singleShot(0, this, [this, kind] { kind == "webapp" ? startPage() : done(); });
        return;
    }
    runStep(this, m_step, node, {"--check", script}, m_dir, 30, [this, kind](int code, QProcess::ExitStatus status, const QString &text) {
        if (!m_running)
            return;
        const bool ok = status == QProcess::NormalExit && code == 0;
        add(tr("Files"), ok, ok ? QString() : tail(text, 8));
        // A page that does not even parse is not worth opening.
        if (ok && kind == "webapp")
            startPage();
        else
            done();
    });
}

QString ProjectChecks::findBrowser() {
    const QString chosen = qEnvironmentVariable("OMAVIBE_BROWSER");
    if (!chosen.isEmpty())
        return QFileInfo(chosen).isExecutable() ? chosen : QString();
    for (const char *name : {"google-chrome-stable", "chromium", "chromium-browser", "google-chrome"}) {
        const QString path = QStandardPaths::findExecutable(name);
        if (!path.isEmpty())
            return path;
    }
    return {};
}

QStringList ProjectChecks::pageErrors(const QString &log) {
    QStringList errors;
    for (const QString &line : log.split('\n', Qt::SkipEmptyParts))
        // Chrome reports every console message as INFO, errors included, so the
        // message says what it is.
        if (line.contains(":ERROR:CONSOLE") || line.contains("OMAVIBE_ERROR") || line.contains("\"Uncaught ")
            || line.contains("Failed to load resource"))
            errors << line.trimmed();
    return errors;
}

// Opens the page in a headless browser, in a copy with a small script added
// that presses every button and some keys: a page that throws, or links to a
// file that is not there, fails; and the screenshots show it to the person.
// Without a browser on the machine the check is skipped, which is not a failure.
void ProjectChecks::startPage() {
    const QString browser = findBrowser();
    if (browser.isEmpty()) {
        done();
        return;
    }
    emit progress(tr("Opening the page"));
    m_copy = std::make_unique<QTemporaryDir>();
    int copied = 0;
    for (QDirIterator it(m_dir, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
         it.hasNext() && copied < 300;) {
        const QString relative = QDir(m_dir).relativeFilePath(it.next());
        if (relative.startsWith('.') || relative.contains("/.") || relative.startsWith("node_modules/")
            || relative.startsWith("build/") || it.fileInfo().size() > 8 * 1024 * 1024)
            continue;
        QDir().mkpath(QFileInfo(m_copy->filePath(relative)).absolutePath());
        QFile::copy(it.filePath(), m_copy->filePath(relative));
        ++copied;
    }
    QFile page(m_copy->filePath("index.html"));
    if (!page.open(QIODevice::ReadWrite)) {
        done();
        return;
    }
    QString html = QString::fromUtf8(page.readAll());
    const QString smoke = QStringLiteral(
        "<script>(function(){window.addEventListener('error',function(e){console.error('OMAVIBE_ERROR '+e.message);});"
        "window.addEventListener('load',function(){var before=document.body.innerText;"
        "var buttons=[].slice.call(document.querySelectorAll('button,[role=button]'));"
        "buttons.forEach(function(b){try{b.click();}catch(e){console.error('OMAVIBE_ERROR '+e.message);}});"
        "['1','+','2','Enter'].forEach(function(k){[document,document.body].forEach(function(t){"
        "t.dispatchEvent(new KeyboardEvent('keydown',{key:k,bubbles:true}));});});"
        "console.log('OMAVIBE_SMOKE buttons='+buttons.length+' changed='+(document.body.innerText!==before));});})();</script>");
    const int body = html.lastIndexOf("</body>", -1, Qt::CaseInsensitive);
    html.insert(body >= 0 ? body : html.size(), smoke);
    page.seek(0);
    page.resize(0);
    page.write(html.toUtf8());
    page.close();

    // The light look and the dark one: a page is meant to follow the desktop.
    // (Blink's setting is 0 for dark and 1 for light.)
    const struct {
        QString name;
        QStringList options;
    } variants[] = {{tr("Page, light"), {"--blink-settings=preferredColorScheme=1"}},
                    {tr("Page, dark"), {"--blink-settings=preferredColorScheme=0"}}};
    m_looks.clear();
    m_looks.reserve(2);
    for (const auto &variant : variants) {
        Look look;
        look.name = variant.name;
        look.options = variant.options;
        m_looks.push_back(std::move(look));
    }
    m_looksLeft = int(m_looks.size());
    for (size_t i = 0; i < m_looks.size(); ++i) {
        Look &look = m_looks[i];
        // The name `omarchy agent look` gives its screenshots, so the chat shows them the same way.
        const QString shot = "/tmp/look-page" + QUuid::createUuid().toString(QUuid::Id128).left(6) + ".png";
        look.image = shot;
        look.process = std::make_unique<QProcess>();
        QProcess *process = look.process.get();
        process->setProcessChannelMode(QProcess::MergedChannels);
        auto *limit = new QTimer(process);
        limit->setSingleShot(true);
        connect(limit, &QTimer::timeout, process, [process] { process->kill(); });
        connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
                [this, i, process](int, QProcess::ExitStatus status) {
                    if (!m_running)
                        return;
                    const QString text = QString::fromUtf8(process->readAll());
                    QStringList errors = pageErrors(text);
                    if (status != QProcess::NormalExit)
                        errors << tr("The browser did not finish");
                    else if (!QFile::exists(m_looks[i].image))
                        errors << tr("The browser made no screenshot");
                    m_looks[i].detail = errors.isEmpty() ? QString() : tail(errors.join('\n'), 6);
                    if (!QFile::exists(m_looks[i].image))
                        m_looks[i].image.clear();
                    m_looks[i].process.release()->deleteLater();
                    if (--m_looksLeft > 0)
                        return;
                    for (const Look &finished : m_looks)
                        add(finished.name, finished.detail.isEmpty(), finished.detail, finished.image);
                    done();
                });
        limit->start(60 * 1000);
        process->start(browser, {"--headless=new", "--disable-gpu", "--no-first-run", "--disable-extensions",
                                 "--user-data-dir=" + m_copy->filePath(QString(".profile%1").arg(i)),
                                 "--enable-logging=stderr", "--v=0", "--virtual-time-budget=4000",
                                 "--window-size=480,720", look.options.at(0), "--screenshot=" + shot,
                                 QUrl::fromLocalFile(m_copy->filePath("index.html")).toString()});
        process->closeWriteChannel();
    }
}
