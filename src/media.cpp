#include "media.h"
#include <QFileInfo>
#include <QLocale>
#include <QRegularExpression>
#include <QSet>

QVariantMap MediaEntry::toMap() const
{
    return {{"kind", int(kind)}, {"id", id}, {"title", title}, {"url", url}, {"thumb", thumb},
            {"detail", detail}, {"subtitles", subtitles}, {"duration", duration}};
}

MediaEntry MediaEntry::fromMap(const QVariantMap &m)
{
    MediaEntry e;
    e.kind = Kind(m.value("kind", int(Video)).toInt());
    e.id = m.value("id").toString();
    e.title = m.value("title").toString();
    e.url = m.value("url").toString();
    e.thumb = m.value("thumb").toString();
    e.detail = m.value("detail").toString();
    e.subtitles = m.value("subtitles").toStringList();
    e.duration = m.value("duration").toDouble();
    if (e.id.isEmpty())
        e.id = e.url;
    return e;
}

MediaEntry::Kind Media::kindForFile(const QString &fileName)
{
    static const QSet<QString> video{
        "mkv", "mp4", "m4v", "avi", "mov", "wmv", "webm", "flv", "mpg", "mpeg", "m2ts", "mts", "ts",
        "vob", "ogv", "ogm", "3gp", "3g2", "asf", "divx", "f4v", "m2v", "mxf", "rm", "rmvb", "wtv",
        "dv", "y4m", "nut", "mk3d", "evo", "tp", "trp"};
    static const QSet<QString> audio{
        "mp3", "flac", "m4a", "m4b", "aac", "ogg", "oga", "opus", "wav", "wma", "aiff", "aif", "ape",
        "alac", "ac3", "eac3", "dts", "mka", "mpc", "wv", "tta", "dsf", "dff", "mid", "amr", "au",
        "thd", "tak"};
    static const QSet<QString> image{"jpg", "jpeg", "png", "webp", "gif", "bmp", "tif", "tiff",
                                     "avif", "jxl", "heic"};
    static const QSet<QString> playlist{"m3u", "m3u8", "pls", "cue"};
    const QString ext = QFileInfo(fileName).suffix().toLower();
    if (video.contains(ext)) return MediaEntry::Video;
    if (audio.contains(ext)) return MediaEntry::Audio;
    if (image.contains(ext)) return MediaEntry::Image;
    if (playlist.contains(ext)) return MediaEntry::Playlist;
    return MediaEntry::Other;
}

QString Media::formatSize(qint64 bytes)
{
    return bytes < 0 ? QString() : QLocale().formattedDataSize(bytes, 1, QLocale::DataSizeTraditionalFormat);
}

QString Media::thumbUrlFor(const QString &path)
{
    return "image://thumb/" + QString::fromLatin1(path.toUtf8().toBase64(
        QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

QString Media::pathFromThumbId(const QString &id)
{
    return QString::fromUtf8(QByteArray::fromBase64(id.toLatin1(), QByteArray::Base64UrlEncoding));
}

QString Media::displayTitle(const QString &fileName)
{
    QString s = QFileInfo(fileName).completeBaseName();
    if (s.isEmpty())
        return fileName;
    // Only scene-style names use dots or underscores in place of every space.
    if (!s.contains(' ')) {
        s.replace('_', ' ');
        static const QRegularExpression dot("(?<!\\d)\\.|\\.(?!\\d)");
        s.replace(dot, " ");
    }
    return s.simplified();
}

bool Media::isSafeRemoteUrl(const QUrl &url)
{
    return url.isValid() && !url.host().isEmpty()
        && (url.scheme() == QLatin1String("http") || url.scheme() == QLatin1String("https"));
}
