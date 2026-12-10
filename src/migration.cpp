#include "migration.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

namespace Migration {

void fromOmachat(const QString &configHome, const QString &dataHome) {
    // Settings: Qt put them under "Unknown Organization" when no organization was set.
    const QString oldSettings = configHome + "/Unknown Organization/omachat.conf";
    const QString newSettings = configHome + "/omavibe/omavibe.conf";
    if (QFileInfo::exists(oldSettings) && !QFileInfo::exists(newSettings)) {
        QDir().mkpath(configHome + "/omavibe");
        QFile::rename(oldSettings, newSettings);
        // The folder goes too when nothing else was in it.
        QDir().rmdir(configHome + "/Unknown Organization");
    }

    // Conversations and screenshots. Messages refer to their screenshots by
    // path, so those paths are rewritten to the new folder.
    const QString oldData = dataHome + "/omachat";
    const QString newData = dataHome + "/omavibe";
    if (QFileInfo(oldData).isDir() && !QFileInfo::exists(newData) && QDir().rename(oldData, newData)) {
        const QFileInfoList files = QDir(newData + "/history").entryInfoList({"*.json"}, QDir::Files);
        for (const QFileInfo &info : files) {
            QFile file(info.absoluteFilePath());
            if (!file.open(QIODevice::ReadWrite))
                continue;
            const QByteArray text = file.readAll();
            file.resize(0);
            file.write(QByteArray(text).replace("/omachat/", "/omavibe/"));
        }
    }
}

} // namespace Migration
