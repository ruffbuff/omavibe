#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>

// The looping ASCII backgrounds the window can show behind the chat: the video
// files in a backgrounds folder, which one is chosen, and whether it plays all
// the time (the default) or only while the agent works. The choice is remembered.
class Backgrounds : public QObject {
    Q_OBJECT
    // {id, name, url} for each file found.
    Q_PROPERTY(QVariantList entries READ entries NOTIFY entriesChanged)
    // The id in use; empty is no background.
    Q_PROPERTY(QString current READ current WRITE setCurrent NOTIFY currentChanged)
    Q_PROPERTY(QString currentUrl READ currentUrl NOTIFY currentChanged)
    Q_PROPERTY(bool always READ always WRITE setAlways NOTIFY alwaysChanged)
    // Whether the picture is recoloured with the theme's accent, or shown as it was drawn.
    Q_PROPERTY(bool matchTheme READ matchTheme WRITE setMatchTheme NOTIFY matchThemeChanged)

public:
    // Tests pass their own folder; the app looks in the usual places.
    explicit Backgrounds(const QString &directory = {}, QObject *parent = nullptr);

    QVariantList entries() const { return m_entries; }
    QString current() const { return m_current; }
    QString currentUrl() const;
    bool always() const { return m_always; }
    bool matchTheme() const { return m_matchTheme; }
    void setMatchTheme(bool match);
    void setCurrent(const QString &id);
    void setAlways(bool always);

    static QStringList searchPaths();

signals:
    void entriesChanged();
    void currentChanged();
    void alwaysChanged();
    void matchThemeChanged();

private:
    QVariantList m_entries;
    QString m_current;
    bool m_always = true;
    bool m_matchTheme = true;
};
