#include "dlna.h"
#include <QTcpServer>
#include <QTcpSocket>
#include <QtTest>

static const char *kDevice = R"(<?xml version="1.0"?><root xmlns="urn:schemas-upnp-org:device-1-0"><device>
<deviceType>urn:schemas-upnp-org:device:MediaServer:1</deviceType><friendlyName>Attic &amp; NAS</friendlyName>
<UDN>uuid:abc-1</UDN><iconList><icon><mimetype>image/png</mimetype><width>48</width><height>48</height><url>/i.png</url></icon></iconList>
<serviceList><service><serviceType>urn:schemas-upnp-org:service:ConnectionManager:1</serviceType><controlURL>/cm</controlURL></service>
<service><serviceType>urn:schemas-upnp-org:service:ContentDirectory:1</serviceType><controlURL>/ctl</controlURL></service></serviceList></device></root>)";

static QString item(int i)
{
    return QString("<item id=\"v%1\"><dc:title>Film %1</dc:title><upnp:class>object.item.videoItem</upnp:class>"
                   "<res protocolInfo=\"http-get:*:video/x-matroska:*\" duration=\"1:02:03.500\" size=\"42\">/f/%1.mkv</res></item>").arg(i);
}
static QString didl(const QString &inner)
{
    return "<DIDL-Lite xmlns=\"urn:schemas-upnp-org:metadata-1-0/DIDL-Lite/\" xmlns:dc=\"http://purl.org/dc/elements/1.1/\" "
           "xmlns:upnp=\"urn:schemas-upnp-org:metadata-1-0/upnp/\" xmlns:sec=\"http://www.sec.co.kr/\">" + inner + "</DIDL-Lite>";
}

class TestDlna : public QObject
{
    Q_OBJECT
    const QUrl base{"http://10.0.0.2:8200/desc.xml"};
private slots:
    void device()
    {
        const auto d = Didl::parseDevice(kDevice, base);
        QVERIFY(d.isValid());
        QCOMPARE(d.name, QString("Attic & NAS"));
        QCOMPARE(d.control, QUrl("http://10.0.0.2:8200/ctl"));
        QCOMPARE(d.icon, QUrl("http://10.0.0.2:8200/i.png"));
    }
    void items()
    {
        const auto v = Didl::parseItems(didl(
            "<container id=\"a/b &amp; c\" childCount=\"3\"><dc:title>Films</dc:title><upnp:class>object.container</upnp:class></container>"
            + item(1) +
            "<item id=\"s\"><dc:title>Subbed</dc:title><upnp:class>object.item.videoItem</upnp:class>"
            "<res protocolInfo=\"http-get:*:video/mp4:*\">http://10.0.0.2/x.mp4</res>"
            "<res protocolInfo=\"http-get:*:text/srt:*\">/x.srt</res><sec:CaptionInfoEx sec:type=\"srt\">/x.srt</sec:CaptionInfoEx></item>"),
            "uuid:abc-1", base);
        QCOMPARE(v.size(), 3);
        QCOMPARE(v[0].kind, MediaEntry::Folder);
        QString udn, obj;
        QVERIFY(Didl::splitUri(v[0].id, &udn, &obj));
        QCOMPARE(udn, QString("uuid:abc-1"));
        QCOMPARE(obj, QString("a/b & c"));
        QCOMPARE(v[1].url, QString("http://10.0.0.2:8200/f/1.mkv"));
        QCOMPARE(v[1].duration, 3723.5);
        QCOMPARE(v[2].subtitles, QStringList{"http://10.0.0.2:8200/x.srt"});
    }
    void hostileUrlsAreDropped()
    {
        for (const char *u : {"file:///etc/passwd", "av://lavfi:testsrc", "edl://x", "\\\\evil\\share\\a.mkv", "C:/secret.mkv"}) {
            const auto v = Didl::parseItems(didl(QString("<item id=\"x\"><dc:title>x</dc:title><upnp:class>object.item.videoItem</upnp:class>"
                "<res protocolInfo=\"http-get:*:video/mp4:*\">%1</res></item>").arg(u)), "u", base);
            for (const auto &e : v) // resolving to the server itself is harmless
                QVERIFY2(e.url.startsWith("http://10.0.0.2:8200/"), qPrintable(e.url));
        }
    }
    void pagesThroughARealSocket()
    {
        QTcpServer http;
        QVERIFY(http.listen(QHostAddress::LocalHost));
        connect(&http, &QTcpServer::newConnection, &http, [&] {
            QTcpSocket *s = http.nextPendingConnection();
            connect(s, &QTcpSocket::readyRead, s, [s, buf = QByteArray()]() mutable {
                buf += s->readAll();
                const auto end = buf.indexOf("\r\n\r\n");
                if (end < 0) return;
                QByteArray body;
                if (buf.startsWith("POST /ctl")) {
                    static const QRegularExpression len("content-length: (\\d+)", QRegularExpression::CaseInsensitiveOption);
                    if (buf.size() < end + 4 + len.match(QString::fromLatin1(buf)).captured(1).toInt()) return;
                    const QString req = QString::fromUtf8(buf);
                    const int start = req.section("<StartingIndex>", 1).section('<', 0, 0).toInt();
                    QString inner;
                    int n = 0;
                    for (int i = start; i < 250 && n < 200; ++i, ++n) inner += item(i);
                    body = QString("<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\"><s:Body><u:BrowseResponse xmlns:u=\"x\">"
                                   "<Result>%1</Result><NumberReturned>%2</NumberReturned><TotalMatches>250</TotalMatches></u:BrowseResponse></s:Body></s:Envelope>")
                               .arg(didl(inner).toHtmlEscaped()).arg(n).toUtf8();
                } else {
                    body = kDevice;
                }
                buf.clear();
                s->write("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                s->disconnectFromHost();
            });
        });
        Dlna dlna;
        QSignalSpy spy(&dlna, &Dlna::serversChanged);
        dlna.addLocation(QUrl(QString("http://127.0.0.1:%1/desc.xml").arg(http.serverPort())));
        QVERIFY(spy.wait(5000));
        QCOMPARE(dlna.servers().size(), 1);
        int got = 0;
        bool finished = false;
        QString err;
        dlna.browse(dlna.servers()[0].toMap()["uri"].toString(), [] { return true; },
                    [&](const QVector<MediaEntry> &v, const QString &e, bool done) { got += v.size(); err = e; finished = done; });
        QTRY_VERIFY_WITH_TIMEOUT(finished, 5000);
        QVERIFY2(err.isEmpty(), qPrintable(err));
        QCOMPARE(got, 250);
    }
};
QTEST_GUILESS_MAIN(TestDlna)
#include "tst_dlna.moc"
