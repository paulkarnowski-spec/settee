#include "didl.h"
#include <QDateTime>
#include <QXmlStreamReader>

namespace Didl {

Device parseDevice(const QByteArray &xml, const QUrl &location)
{
    Device root, found;
    QUrl base = location;
    int bestIcon = 0;
    QString type, control;
    int depth = 0;
    QXmlStreamReader r(xml);
    while (!r.atEnd()) {
        const auto tok = r.readNext();
        if (tok == QXmlStreamReader::StartElement) {
            const auto n = r.name();
            if (n == u"device") {
                ++depth;
                // An embedded MediaServer inside another device has its own UDN.
                root.udn.clear();
            } else if (n == u"URLBase") {
                const QUrl u(r.readElementText().trimmed());
                if (u.isValid() && !u.isEmpty())
                    base = u;
            } else if (n == u"UDN") {
                root.udn = r.readElementText().trimmed();
            } else if (n == u"friendlyName") {
                root.name = r.readElementText().trimmed();
            } else if (n == u"icon") {
                int width = 0;
                QString url, mime;
                while (r.readNextStartElement()) {
                    if (r.name() == u"width") width = r.readElementText().toInt();
                    else if (r.name() == u"url") url = r.readElementText().trimmed();
                    else if (r.name() == u"mimetype") mime = r.readElementText();
                    else r.skipCurrentElement();
                }
                if (width > bestIcon && (mime.contains("png") || mime.contains("jp"))) {
                    bestIcon = width;
                    root.icon = base.resolved(QUrl(url));
                }
            } else if (n == u"service") {
                type.clear();
                control.clear();
                while (r.readNextStartElement()) {
                    if (r.name() == u"serviceType") type = r.readElementText().trimmed();
                    else if (r.name() == u"controlURL") control = r.readElementText().trimmed();
                    else r.skipCurrentElement();
                }
                if (type.contains(":ContentDirectory:") && !found.isValid()) {
                    found = root;
                    found.service = type;
                    found.control = base.resolved(QUrl(control));
                }
            }
        }
    }
    if (!Media::isSafeRemoteUrl(found.control))
        return {};
    if (!Media::isSafeRemoteUrl(found.icon))
        found.icon.clear();
    return found;
}

BrowseResult parseBrowseResponse(const QByteArray &xml)
{
    BrowseResult out;
    QXmlStreamReader r(xml);
    while (!r.atEnd()) {
        if (r.readNext() != QXmlStreamReader::StartElement)
            continue;
        if (r.name() == u"Result") out.didl = r.readElementText();
        else if (r.name() == u"NumberReturned") out.returned = r.readElementText().toInt();
        else if (r.name() == u"TotalMatches") out.total = r.readElementText().toInt();
        else if (r.name() == u"errorDescription") out.error = r.readElementText();
    }
    if (r.hasError() && out.didl.isEmpty() && out.error.isEmpty())
        out.error = r.errorString();
    return out;
}

double parseDuration(const QString &s)
{
    double t = 0;
    for (const QString &part : s.split(':'))
        t = t * 60 + part.toDouble();
    return t;
}

QString makeUri(const QString &udn, const QString &objectId)
{
    return "dlna://" + QString::fromLatin1(QUrl::toPercentEncoding(udn)) + '/'
        + QString::fromLatin1(QUrl::toPercentEncoding(objectId));
}

bool splitUri(const QString &uri, QString *udn, QString *objectId)
{
    if (!uri.startsWith("dlna://"))
        return false;
    const QString rest = uri.mid(7);
    const int slash = rest.indexOf('/');
    if (slash < 0)
        return false;
    *udn = QUrl::fromPercentEncoding(rest.left(slash).toLatin1());
    *objectId = QUrl::fromPercentEncoding(rest.mid(slash + 1).toLatin1());
    return true;
}

QVector<MediaEntry> parseItems(const QString &didl, const QString &udn, const QUrl &base)
{
    QVector<MediaEntry> out;
    QXmlStreamReader r(didl);
    auto resolve = [&](const QString &s) -> QString {
        const QUrl u = base.resolved(QUrl(s.trimmed()));
        return Media::isSafeRemoteUrl(u) ? u.toString(QUrl::FullyEncoded) : QString();
    };
    while (!r.atEnd()) {
        if (r.readNext() != QXmlStreamReader::StartElement)
            continue;
        const bool container = r.name() == u"container";
        if (!container && r.name() != u"item")
            continue;
        MediaEntry e;
        e.id = makeUri(udn, r.attributes().value("id").toString());
        QString upnpClass, artist, mime;
        while (r.readNextStartElement()) {
            const auto n = r.name();
            const auto attrs = r.attributes();
            if (n == u"title") {
                e.title = r.readElementText().trimmed();
            } else if (n == u"class") {
                upnpClass = r.readElementText();
            } else if (n == u"artist" || n == u"creator") {
                const QString a = r.readElementText().trimmed();
                if (artist.isEmpty())
                    artist = a;
            } else if (n == u"albumArtURI") {
                const QString u = resolve(r.readElementText());
                if (e.thumb.isEmpty())
                    e.thumb = u;
            } else if (n == u"date") {
                e.modified = QDateTime::fromString(r.readElementText().trimmed(), Qt::ISODate).toMSecsSinceEpoch();
            } else if (n == u"CaptionInfoEx" || n == u"CaptionInfo") {
                const QString u = resolve(r.readElementText());
                if (!u.isEmpty() && !e.subtitles.contains(u))
                    e.subtitles << u;
            } else if (n == u"res") {
                const QString type = attrs.value("protocolInfo").toString().section(':', 2, 2).toLower();
                const double dur = parseDuration(attrs.value("duration").toString());
                const qint64 size = attrs.value("size").isEmpty() ? -1 : attrs.value("size").toLongLong();
                const QString u = resolve(r.readElementText());
                if (u.isEmpty())
                    continue;
                if (type.contains("srt") || type.contains("subrip") || type.startsWith("text/")) {
                    if (!e.subtitles.contains(u))
                        e.subtitles << u;
                } else if (e.url.isEmpty()) {
                    // Servers list the original first and transcodes after it.
                    e.url = u;
                    e.duration = dur;
                    e.size = size;
                    mime = type;
                } else if (type.startsWith("image/") && !mime.startsWith("image/") && e.thumb.isEmpty()) {
                    e.thumb = u;
                }
            } else {
                r.skipCurrentElement();
            }
        }
        if (container) {
            e.kind = MediaEntry::Folder;
            e.url.clear();
        } else {
            if (upnpClass.contains("videoItem") || mime.startsWith("video/")) e.kind = MediaEntry::Video;
            else if (upnpClass.contains("audioItem") || mime.startsWith("audio/")) e.kind = MediaEntry::Audio;
            else if (upnpClass.contains("imageItem") || mime.startsWith("image/")) e.kind = MediaEntry::Image;
            if (e.url.isEmpty() || e.kind == MediaEntry::Other)
                continue;
            if (e.kind == MediaEntry::Audio)
                e.detail = artist;
            if (e.kind == MediaEntry::Image && e.thumb.isEmpty())
                e.thumb = e.url;
        }
        if (e.title.isEmpty())
            e.title = "Untitled";
        out << e;
    }
    return out;
}

QByteArray browseRequest(const QString &service, const QString &objectId, int start, int count)
{
    return QString(
        "<?xml version=\"1.0\" encoding=\"utf-8\"?>"
        "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
        "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body>"
        "<u:Browse xmlns:u=\"%1\"><ObjectID>%2</ObjectID>"
        "<BrowseFlag>BrowseDirectChildren</BrowseFlag><Filter>*</Filter>"
        "<StartingIndex>%3</StartingIndex><RequestedCount>%4</RequestedCount>"
        "<SortCriteria></SortCriteria></u:Browse></s:Body></s:Envelope>")
        .arg(service.toHtmlEscaped(), objectId.toHtmlEscaped())
        .arg(start).arg(count).toUtf8();
}

}
