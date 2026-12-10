#include "folderpicker.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QUrl>

namespace {
constexpr auto service = "org.freedesktop.portal.Desktop";
constexpr auto request = "org.freedesktop.portal.Request";
}

void FolderPicker::pick(const QString &title) {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        emit failed(bus.lastError().message());
        return;
    }
    // The portal answers on a request path we can work out in advance, so we
    // listen before asking and cannot miss a fast answer.
    const QString token = QStringLiteral("omachat%1").arg(++m_counter);
    const QString sender = bus.baseService().mid(1).replace('.', '_');
    if (!m_request.isEmpty())
        bus.disconnect(service, m_request, request, "Response", this, SLOT(response(uint, QVariantMap)));
    m_request = "/org/freedesktop/portal/desktop/request/" + sender + "/" + token;
    bus.connect(service, m_request, request, "Response", this, SLOT(response(uint, QVariantMap)));

    QDBusMessage call = QDBusMessage::createMethodCall(service, "/org/freedesktop/portal/desktop",
                                                       "org.freedesktop.portal.FileChooser", "OpenFile");
    call << QString() << title << QVariantMap{{"directory", true}, {"handle_token", token}};
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *done) {
        const QDBusPendingReply<QDBusObjectPath> reply = *done;
        if (reply.isError())
            emit failed(reply.error().message());
        done->deleteLater();
    });
}

void FolderPicker::response(uint code, const QVariantMap &results) {
    QDBusConnection::sessionBus().disconnect(service, m_request, request, "Response", this,
                                             SLOT(response(uint, QVariantMap)));
    m_request.clear();
    // 0 is a choice; 1 is the user closing the dialog, which is not a failure.
    if (code != 0)
        return;
    const QStringList uris = qdbus_cast<QStringList>(results.value("uris"));
    if (!uris.isEmpty())
        emit picked(QUrl(uris.first()).toLocalFile());
}
