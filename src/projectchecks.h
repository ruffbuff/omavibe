#pragma once

#include <QObject>
#include <QProcess>
#include <QStringList>
#include <QTemporaryDir>
#include <QVariantList>

#include <memory>
#include <vector>

// What Omarchy asks of every app, checked by Omavibe itself after the agent has
// built something, so "done" does not depend on the agent remembering to look:
// the QML lints clean, the tests pass, and the window looks right in a light
// theme, in Danish and in Arabic. A web app or a game gets a lighter check.
//
// Each result is {name, ok, detail, image}: the image is the path of a
// screenshot from `omarchy agent look`, or empty.
class ProjectChecks : public QObject {
    Q_OBJECT

public:
    explicit ProjectChecks(QObject *parent = nullptr);
    ~ProjectChecks() override;

    bool running() const { return m_running; }

    // `kind` is "app", "webapp" or "game"; `dir` is the project folder and
    // `name` its binary or title.
    void start(const QString &kind, const QString &dir, const QString &name);
    void cancel();

    // The qmllint warnings that matter: Omarchy's own starter produces one that
    // works regardless, and it is not the agent's to fix.
    static QStringList lintProblems(const QString &output);
    static QString tail(const QString &output, int lines);
    // The browser that can load a page headless, or empty. OMAVIBE_BROWSER overrides the search.
    static QString findBrowser();
    // The console lines of a page load that are errors (an uncaught exception, a missing file).
    static QStringList pageErrors(const QString &log);

signals:
    void runningChanged();
    // What is being checked now, for the status line.
    void progress(const QString &what);
    void finished(const QVariantList &results);

private:
    struct Look {
        QString name;
        QStringList options;
        QString detail;
        QString image;
        std::unique_ptr<QProcess> process;
    };

    void startApp();
    void startLooks();
    void startFiles(const QString &kind);
    void startPage();
    void runTests();
    void done();
    void add(const QString &name, bool ok, const QString &detail, const QString &image = {});

    QString m_dir;
    QString m_name;
    bool m_running = false;
    QVariantList m_results;
    std::unique_ptr<QProcess> m_step;
    std::vector<Look> m_looks;
    int m_looksLeft = 0;
    std::unique_ptr<QTemporaryDir> m_copy;
};
