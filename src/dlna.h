#pragma once
#include "didl.h"
#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QSet>
#include <functional>

class QUdpSocket;

// Finds media servers with SSDP and browses them with ContentDirectory SOAP calls.
class Dlna : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList servers READ servers NOTIFY serversChanged)
public:
    using BrowseCallback = std::function<void(const QVector<MediaEntry> &, const QString &error, bool done)>;

    explicit Dlna(QObject *parent = nullptr);
    QVariantList servers() const;
    Q_INVOKABLE void search();
    void addLocation(const QUrl &location);
    // Calls back once per page. `alive` is checked before each callback.
    void browse(const QString &uri, std::function<bool()> alive, BrowseCallback cb);

signals:
    void serversChanged();

private:
    void sendSearch();
    void readReplies(QUdpSocket *s);
    void fetchPage(const Didl::Device &d, const QString &objectId, int start,
                   std::function<bool()> alive, BrowseCallback cb);

    QNetworkAccessManager m_net;
    QHash<QString, Didl::Device> m_devices;
    QSet<QUrl> m_known;
    QList<QUdpSocket *> m_sockets;
};
