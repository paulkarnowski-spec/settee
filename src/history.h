#pragma once
#include "media.h"
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QTimer>

// Remembers where each file was stopped, in one small JSON file.
class History : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList recent READ recent NOTIFY changed)
public:
    explicit History(const QString &file, QObject *parent = nullptr);
    ~History() override;

    void record(const MediaEntry &e, double position, double duration);
    double resumePosition(const QString &id) const; // 0 when finished or barely begun
    double progress(const QString &id) const;       // 0..1, 1 when finished
    QVariantList recent() const;                    // unfinished, newest first
    Q_INVOKABLE void forget(const QString &id);
    Q_INVOKABLE void clear();
    void save();

signals:
    void changed();

private:
    void touch();
    QString m_file;
    QHash<QString, QJsonObject> m_items;
    QTimer m_saveTimer;
};
