#pragma once

#include <QObject>
#include <QVariantMap>

// Asks the desktop for a folder through xdg-desktop-portal, never a Qt dialog,
// so it is the same native chooser every other Omarchy app opens.
class FolderPicker : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;
    void pick(const QString &title);

signals:
    void picked(const QString &path);
    // The portal is missing, or refused to open.
    void failed(const QString &reason);

private slots:
    void response(uint code, const QVariantMap &results);

private:
    QString m_request;
    int m_counter = 0;
};
