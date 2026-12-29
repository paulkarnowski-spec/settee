#pragma once
#include <QByteArray>
#include <QVector>
#include <optional>

// Steam's binary VDF, as used by shortcuts.vdf. Order and unknown keys survive
// a round trip, so other people's shortcuts come out exactly as they went in.
struct VdfNode {
    enum Type : quint8 { Map = 0, String = 1, Int = 2, Float = 3, Color = 6, UInt64 = 7, End = 8, Int64 = 10 };
    Type type = Map;
    QByteArray key;
    QByteArray value;           // raw bytes for everything except Map
    QVector<VdfNode> children;

    static VdfNode string(const QByteArray &k, const QByteArray &v) { return {String, k, v, {}}; }
    static VdfNode integer(const QByteArray &k, quint32 v);
    static VdfNode map(const QByteArray &k, QVector<VdfNode> c = {}) { return {Map, k, {}, std::move(c)}; }
    VdfNode *find(const QByteArray &k);              // keys are case-insensitive in Steam
    quint32 toUInt() const;
};

namespace Vdf {
std::optional<QVector<VdfNode>> parse(const QByteArray &data);
QByteArray write(const QVector<VdfNode> &nodes);
}
