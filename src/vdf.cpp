#include "vdf.h"
#include <QtEndian>

VdfNode VdfNode::integer(const QByteArray &k, quint32 v)
{
    QByteArray b(4, 0);
    qToLittleEndian(v, b.data());
    return {Int, k, b, {}};
}

VdfNode *VdfNode::find(const QByteArray &k)
{
    for (auto &c : children)
        if (c.key.compare(k, Qt::CaseInsensitive) == 0)
            return &c;
    return nullptr;
}

quint32 VdfNode::toUInt() const
{
    return value.size() == 4 ? qFromLittleEndian<quint32>(value.constData()) : 0;
}

static bool readString(const QByteArray &d, qsizetype &p, QByteArray &out)
{
    const auto e = d.indexOf('\0', p);
    if (e < 0)
        return false;
    out = d.mid(p, e - p);
    p = e + 1;
    return true;
}

static bool readMap(const QByteArray &d, qsizetype &p, QVector<VdfNode> &out, int depth)
{
    if (depth > 32)
        return false;
    while (p < d.size()) {
        VdfNode n;
        n.type = VdfNode::Type(quint8(d[p++]));
        if (n.type == VdfNode::End)
            return true;
        if (!readString(d, p, n.key))
            return false;
        int width = 0;
        switch (n.type) {
        case VdfNode::Map:
            if (!readMap(d, p, n.children, depth + 1)) return false;
            break;
        case VdfNode::String:
            if (!readString(d, p, n.value)) return false;
            break;
        case VdfNode::Int: case VdfNode::Float: case VdfNode::Color: width = 4; break;
        case VdfNode::UInt64: case VdfNode::Int64: width = 8; break;
        default: return false;
        }
        if (width) {
            if (p + width > d.size()) return false;
            n.value = d.mid(p, width);
            p += width;
        }
        out << n;
    }
    return false; // ran out of data before the closing marker
}

std::optional<QVector<VdfNode>> Vdf::parse(const QByteArray &data)
{
    QVector<VdfNode> out;
    qsizetype p = 0;
    if (!readMap(data, p, out, 0) || p != data.size())
        return std::nullopt;
    return out;
}

QByteArray Vdf::write(const QVector<VdfNode> &nodes)
{
    QByteArray b;
    for (const auto &n : nodes) {
        b += char(n.type);
        b += n.key;
        b += '\0';
        if (n.type == VdfNode::Map) {
            b += write(n.children);
        } else {
            b += n.value;
            if (n.type == VdfNode::String)
                b += '\0';
        }
    }
    b += char(VdfNode::End);
    return b;
}
