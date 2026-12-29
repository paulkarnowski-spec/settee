#pragma once
#include "media.h"
#include <QAbstractListModel>

class Dlna;
class History;

// Contents of one folder, wherever it lives: a disk, a Windows share or a DLNA server.
class Browser : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(bool loading READ loading NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY stateChanged)
    Q_PROPERTY(bool mostlyAudio READ mostlyAudio NOTIFY stateChanged)
    Q_PROPERTY(QString uri READ uri NOTIFY stateChanged)
    Q_PROPERTY(QString sort READ sort WRITE setSort NOTIFY sortChanged) // name, newest, largest
public:
    enum Role { KindRole = Qt::UserRole + 1, IdRole, TitleRole, ThumbRole, DetailRole, ProgressRole, DurationRole };

    Browser(Dlna *dlna, History *history, QObject *parent = nullptr);
    int rowCount(const QModelIndex & = {}) const override { return int(m_items.size()); }
    QVariant data(const QModelIndex &i, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    bool loading() const { return m_loading; }
    QString error() const { return m_error; }
    bool mostlyAudio() const { return m_mostlyAudio; }
    QString uri() const { return m_uri; }
    QString sort() const { return m_sort; }
    void setSort(const QString &s);

    Q_INVOKABLE void open(const QString &uri);
    Q_INVOKABLE QVariantMap entry(int row) const;
    // The file at `row` plus everything of the same type around it.
    Q_INVOKABLE QVariantMap queueFrom(int row) const;
    Q_INVOKABLE int rowOf(const QString &id) const;

    struct Listing { QVector<MediaEntry> items; QString error; };
    static Listing listFolder(const QString &path);

signals:
    void stateChanged();
    void sortChanged();

private:
    void add(QVector<MediaEntry> items, const QString &error, bool done);
    void sortItems(QVector<MediaEntry> &v) const;

    Dlna *m_dlna;
    History *m_history;
    QVector<MediaEntry> m_items;
    QString m_uri, m_error, m_sort = "name";
    bool m_loading = false, m_mostlyAudio = false;
    int m_generation = 0;
};
