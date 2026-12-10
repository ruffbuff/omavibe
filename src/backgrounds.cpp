#include "backgrounds.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>

namespace {
// The names people see for the backgrounds that ship with the app.
QString displayName(const QString &id) {
    if (id == "moon")
        return Backgrounds::tr("Moon over the meadow");
    if (id == "vortex")
        return Backgrounds::tr("Vortex");
    QString name = id;
    name.replace('-', ' ').replace('_', ' ');
    return name.left(1).toUpper() + name.mid(1);
}
}

QStringList Backgrounds::searchPaths() {
    QStringList paths;
    // Tests and people trying a folder of their own.
    if (const QString env = qEnvironmentVariable("OMACHAT_BACKGROUNDS"); !env.isEmpty())
        return {env};
    paths << QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, "omachat/backgrounds",
                                       QStandardPaths::LocateDirectory);
    // Run from build/ inside the source tree.
    paths << QCoreApplication::applicationDirPath() + "/../share/backgrounds";
    return paths;
}

Backgrounds::Backgrounds(const QString &directory, QObject *parent) : QObject(parent) {
    const QStringList folders = directory.isEmpty() ? searchPaths() : QStringList{directory};
    for (const QString &folder : folders) {
        const QFileInfoList files = QDir(folder).entryInfoList({"*.mp4", "*.webm", "*.mkv"}, QDir::Files, QDir::Name);
        for (const QFileInfo &file : files) {
            const QString id = file.completeBaseName();
            bool known = false;
            for (const QVariant &entry : std::as_const(m_entries))
                known = known || entry.toMap().value("id").toString() == id;
            if (!known)
                m_entries.append(QVariantMap{{"id", id}, {"name", displayName(id)},
                                             {"url", QUrl::fromLocalFile(file.absoluteFilePath()).toString()}});
        }
    }

    // Nothing chosen yet shows the first one: that is what the app looks like
    // out of the box. Choosing "none" is remembered as such.
    QSettings settings;
    const QString saved = settings.value("background/id").toString();
    const bool chosen = settings.contains("background/id");
    for (const QVariant &entry : std::as_const(m_entries))
        if (entry.toMap().value("id").toString() == saved)
            m_current = saved;
    // Nothing chosen, or the file chosen is gone: show the first. Only an
    // explicit "none" stays none.
    if (!m_entries.isEmpty() && (!chosen || (!saved.isEmpty() && m_current.isEmpty())))
        m_current = m_entries.first().toMap().value("id").toString();
    // Moving by default: that is the point of an animated background.
    m_always = settings.value("background/always", true).toBool();
    m_matchTheme = settings.value("background/matchTheme", true).toBool();
}

QString Backgrounds::currentUrl() const {
    for (const QVariant &entry : m_entries)
        if (entry.toMap().value("id").toString() == m_current)
            return entry.toMap().value("url").toString();
    return {};
}

void Backgrounds::setCurrent(const QString &id) {
    bool known = id.isEmpty();
    for (const QVariant &entry : m_entries)
        known = known || entry.toMap().value("id").toString() == id;
    if (!known || id == m_current)
        return;
    m_current = id;
    QSettings().setValue("background/id", id);
    emit currentChanged();
}

void Backgrounds::setAlways(bool always) {
    if (always == m_always)
        return;
    m_always = always;
    QSettings().setValue("background/always", always);
    emit alwaysChanged();
}

void Backgrounds::setMatchTheme(bool match) {
    if (match == m_matchTheme)
        return;
    m_matchTheme = match;
    QSettings().setValue("background/matchTheme", match);
    emit matchThemeChanged();
}
