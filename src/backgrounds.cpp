#include "backgrounds.h"

#include <QSettings>

Backgrounds::Backgrounds(QObject *parent) : QObject(parent) {
    m_entries = {QVariantMap{{"id", "moon"}, {"name", tr("Moon over the meadow")}},
                 QVariantMap{{"id", "vortex"}, {"name", tr("Vortex")}}};

    // Nothing chosen yet shows the first one: that is what the app looks like
    // out of the box. Choosing "none" is remembered as such.
    QSettings settings;
    m_current = "moon";
    if (settings.contains("background/id")) {
        const QString saved = settings.value("background/id").toString();
        if (saved.isEmpty() || saved == "vortex")
            m_current = saved;
    }
    // Moving by default: that is the point of an animated background.
    m_always = settings.value("background/always", true).toBool();
}

void Backgrounds::setCurrent(const QString &id) {
    if (id != "" && id != "moon" && id != "vortex")
        return;
    if (id == m_current)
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
