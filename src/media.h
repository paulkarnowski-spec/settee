#pragma once
#include <QString>
#include <QUrl>
#include <QVariantMap>
#include <QVector>

// One thing that can be listed: a folder, a file or a DLNA object.
struct MediaEntry {
    enum Kind { Folder, Video, Audio, Image, Playlist, Other };
    Kind kind = Other;
    QString id;       // stable key, used for resume positions and navigation
    QString title;
    QString url;      // what mpv opens; empty for folders
    QString thumb;    // image URL, may be empty
    QString detail;   // short secondary text
    QStringList subtitles;
    qint64 size = -1;
    qint64 modified = 0; // ms since epoch
    double duration = 0;

    QVariantMap toMap() const;
    static MediaEntry fromMap(const QVariantMap &m);
};

namespace Media {
MediaEntry::Kind kindForFile(const QString &fileName);
QString formatSize(qint64 bytes);
QString thumbUrlFor(const QString &path);     // image://thumb/<encoded path>
QString pathFromThumbId(const QString &id);
// "Some.Show.S01E02.1080p.mkv" stays recognisable but reads better on a TV.
QString displayTitle(const QString &fileName);
// DLNA servers and shares are not trusted to name local files or mpv pseudo
// protocols, so anything they supply has to be plain http(s).
bool isSafeRemoteUrl(const QUrl &url);
}
