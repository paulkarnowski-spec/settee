#pragma once
#include "media.h"
#include <QByteArray>

// Parsers for the three XML documents a DLNA media server sends us.
namespace Didl {
struct Device {
    QString udn, name;
    QUrl icon, control;
    QString service;
    bool isValid() const { return !udn.isEmpty() && control.isValid(); }
};
struct BrowseResult {
    QString didl;
    int returned = 0, total = 0;
    QString error;
};
Device parseDevice(const QByteArray &xml, const QUrl &location);
BrowseResult parseBrowseResponse(const QByteArray &xml);
QVector<MediaEntry> parseItems(const QString &didl, const QString &udn, const QUrl &base);
QByteArray browseRequest(const QString &service, const QString &objectId, int start, int count);
double parseDuration(const QString &s); // H+:MM:SS[.F]
QString makeUri(const QString &udn, const QString &objectId);
bool splitUri(const QString &uri, QString *udn, QString *objectId);
}
