#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>

// The animated ASCII backgrounds the window can show behind the chat: which
// scenes there are, which one is chosen, and whether it moves all the time
// (the default) or only while the agent works. The choice is remembered.
class Backgrounds : public QObject {
    Q_OBJECT
    // {id, name} for each scene.
    Q_PROPERTY(QVariantList entries READ entries CONSTANT)
    // The id in use; empty is no background.
    Q_PROPERTY(QString current READ current WRITE setCurrent NOTIFY currentChanged)
    Q_PROPERTY(bool always READ always WRITE setAlways NOTIFY alwaysChanged)

public:
    explicit Backgrounds(QObject *parent = nullptr);

    QVariantList entries() const { return m_entries; }
    QString current() const { return m_current; }
    bool always() const { return m_always; }
    void setCurrent(const QString &id);
    void setAlways(bool always);

signals:
    void currentChanged();
    void alwaysChanged();

private:
    QVariantList m_entries;
    QString m_current;
    bool m_always = true;
};
