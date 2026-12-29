#include "dlna.h"
#include <QNetworkInterface>
#include <QNetworkReply>
#include <QTimer>
#include <QUdpSocket>
#include <algorithm>

static const QHostAddress kGroup(QStringLiteral("239.255.255.250"));
static constexpr quint16 kPort = 1900;
static constexpr int kPage = 200;
static constexpr int kMaxItems = 20000;

Dlna::Dlna(QObject *parent) : QObject(parent) {}

QVariantList Dlna::servers() const
{
    QVariantList out;
    for (const auto &d : m_devices)
        out << QVariantMap{{"title", d.name}, {"uri", Didl::makeUri(d.udn, "0")},
                           {"icon", d.icon.toString(QUrl::FullyEncoded)}, {"host", d.control.host()}};
    std::sort(out.begin(), out.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap()["title"].toString().localeAwareCompare(b.toMap()["title"].toString()) < 0;
    });
    return out;
}

void Dlna::search()
{
    qDeleteAll(m_sockets);
    m_sockets.clear();
    m_known.clear();
    // One socket per address: a PC with a VPN or a virtual switch would
    // otherwise only ask on whichever network the OS happens to prefer.
    for (const QNetworkInterface &nic : QNetworkInterface::allInterfaces()) {
        const auto f = nic.flags();
        if (!(f & QNetworkInterface::IsUp) || !(f & QNetworkInterface::IsRunning))
            continue;
        for (const QNetworkAddressEntry &a : nic.addressEntries()) {
            if (a.ip().protocol() != QAbstractSocket::IPv4Protocol)
                continue;
            auto *s = new QUdpSocket(this);
            if (!s->bind(a.ip(), 0)) {
                delete s;
                continue;
            }
            s->setMulticastInterface(nic);
            s->setSocketOption(QAbstractSocket::MulticastTtlOption, 4);
            connect(s, &QUdpSocket::readyRead, this, [this, s] { readReplies(s); });
            m_sockets << s;
        }
    }
    sendSearch();
    // UDP gets lost, particularly on Wi-Fi, so ask three times.
    QTimer::singleShot(700, this, &Dlna::sendSearch);
    QTimer::singleShot(2500, this, &Dlna::sendSearch);
}

void Dlna::sendSearch()
{
    for (const char *st : {"urn:schemas-upnp-org:device:MediaServer:1",
                           "urn:schemas-upnp-org:service:ContentDirectory:1"}) {
        const QByteArray msg = QByteArray("M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\n"
                                          "MAN: \"ssdp:discover\"\r\nMX: 2\r\nST: ") + st + "\r\n\r\n";
        for (QUdpSocket *s : std::as_const(m_sockets))
            s->writeDatagram(msg, kGroup, kPort);
    }
}

void Dlna::readReplies(QUdpSocket *s)
{
    while (s->hasPendingDatagrams()) {
        QByteArray buf(int(s->pendingDatagramSize()), 0);
        s->readDatagram(buf.data(), buf.size());
        for (const QByteArray &line : buf.split('\n'))
            if (line.toLower().startsWith("location:"))
                addLocation(QUrl(QString::fromUtf8(line.mid(9).trimmed())));
    }
}

void Dlna::addLocation(const QUrl &location)
{
    if (!Media::isSafeRemoteUrl(location) || m_known.contains(location) || m_known.size() > 200)
        return;
    m_known.insert(location);
    QNetworkRequest req(location);
    req.setTransferTimeout(6000);
    QNetworkReply *reply = m_net.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, location] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            m_known.remove(location);
            return;
        }
        const Didl::Device d = Didl::parseDevice(reply->readAll(), location);
        if (!d.isValid())
            return;
        m_devices.insert(d.udn, d);
        emit serversChanged();
    });
}

void Dlna::browse(const QString &uri, std::function<bool()> alive, BrowseCallback cb)
{
    QString udn, object;
    if (!Didl::splitUri(uri, &udn, &object) || !m_devices.contains(udn)) {
        cb({}, tr("That media server isn't answering. Check that it's switched on."), true);
        return;
    }
    fetchPage(m_devices.value(udn), object, 0, std::move(alive), std::move(cb));
}

void Dlna::fetchPage(const Didl::Device &d, const QString &objectId, int start,
                     std::function<bool()> alive, BrowseCallback cb)
{
    QNetworkRequest req(d.control);
    req.setHeader(QNetworkRequest::ContentTypeHeader, "text/xml; charset=\"utf-8\"");
    req.setRawHeader("SOAPACTION", '"' + d.service.toUtf8() + "#Browse\"");
    req.setTransferTimeout(20000);
    QNetworkReply *reply = m_net.post(req, Didl::browseRequest(d.service, objectId, start, kPage));
    connect(reply, &QNetworkReply::finished, this, [=, this] {
        reply->deleteLater();
        if (!alive())
            return;
        const auto res = Didl::parseBrowseResponse(reply->readAll());
        if (reply->error() != QNetworkReply::NoError || !res.error.isEmpty()) {
            cb({}, res.error.isEmpty() || reply->error() < 400 ? reply->errorString() : res.error, true);
            return;
        }
        const auto items = Didl::parseItems(res.didl, d.udn, d.control);
        const int next = start + res.returned;
        // Some servers report TotalMatches as 0 when they don't know it.
        const bool more = res.returned > 0 && next < kMaxItems
            && (res.total > next || (res.total == 0 && res.returned == kPage));
        cb(items, {}, !more);
        if (more && alive())
            fetchPage(d, objectId, next, alive, cb);
    });
}
