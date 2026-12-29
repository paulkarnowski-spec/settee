#include "history.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <algorithm>

static constexpr int kMax = 1000;

static bool finished(double pos, double dur)
{
    // The credits count as finished: the last 5%, but never more than 5 minutes.
    return dur > 0 && pos >= dur - std::min(dur * 0.05, 300.0);
}

History::History(const QString &file, QObject *parent) : QObject(parent), m_file(file)
{
    QFile f(file);
    if (f.open(QIODevice::ReadOnly))
        for (const auto &v : QJsonDocument::fromJson(f.readAll()).array()) {
            const QJsonObject o = v.toObject();
            if (!o["id"].toString().isEmpty())
                m_items.insert(o["id"].toString(), o);
        }
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(2000);
    connect(&m_saveTimer, &QTimer::timeout, this, &History::save);
}

History::~History()
{
    if (m_saveTimer.isActive())
        save();
}

void History::record(const MediaEntry &e, double position, double duration)
{
    if (e.id.isEmpty() || e.kind == MediaEntry::Image)
        return;
    QJsonObject o = QJsonObject::fromVariantMap(e.toMap());
    o["position"] = position;
    o["duration"] = duration;
    o["at"] = double(QDateTime::currentMSecsSinceEpoch());
    m_items.insert(e.id, o);
    touch();
}

double History::resumePosition(const QString &id) const
{
    const auto o = m_items.value(id);
    const double pos = o["position"].toDouble(), dur = o["duration"].toDouble();
    return pos < 20 || finished(pos, dur) ? 0 : pos;
}

double History::progress(const QString &id) const
{
    const auto o = m_items.value(id);
    const double pos = o["position"].toDouble(), dur = o["duration"].toDouble();
    if (dur <= 0)
        return 0;
    return finished(pos, dur) ? 1 : pos / dur;
}

QVariantList History::recent() const
{
    QVector<QJsonObject> list;
    for (const auto &o : m_items)
        if (o["kind"].toInt() == MediaEntry::Video && resumePosition(o["id"].toString()) > 0)
            list << o;
    std::sort(list.begin(), list.end(), [](const auto &a, const auto &b) {
        return a["at"].toDouble() > b["at"].toDouble();
    });
    QVariantList out;
    for (const auto &o : list) {
        if (out.size() == 20)
            break;
        QVariantMap m = o.toVariantMap();
        m["progress"] = progress(o["id"].toString());
        out << m;
    }
    return out;
}

void History::forget(const QString &id)
{
    if (m_items.remove(id))
        touch();
}

void History::clear()
{
    m_items.clear();
    touch();
}

void History::touch()
{
    m_saveTimer.start();
    emit changed();
}

void History::save()
{
    QVector<QJsonObject> list(m_items.cbegin(), m_items.cend());
    std::sort(list.begin(), list.end(), [](const auto &a, const auto &b) {
        return a["at"].toDouble() > b["at"].toDouble();
    });
    if (list.size() > kMax)
        list.resize(kMax);
    QJsonArray arr;
    for (const auto &o : list)
        arr << o;
    QDir().mkpath(QFileInfo(m_file).path());
    QSaveFile f(m_file);
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(arr).toJson(QJsonDocument::Compact));
        f.commit();
    }
}
