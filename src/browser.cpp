#include "browser.h"
#include "dlna.h"
#include "history.h"
#include <QCollator>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QPointer>
#include <QThreadPool>
#include <algorithm>
#ifdef Q_OS_WIN
#include <windows.h>
#include <lm.h>
#endif

Browser::Browser(Dlna *dlna, History *history, QObject *parent)
    : QAbstractListModel(parent), m_dlna(dlna), m_history(history)
{
    connect(history, &History::changed, this, [this] {
        if (!m_items.isEmpty())
            emit dataChanged(index(0), index(rowCount() - 1), {ProgressRole});
    });
}

QHash<int, QByteArray> Browser::roleNames() const
{
    return {{KindRole, "kind"}, {IdRole, "entryId"}, {TitleRole, "title"}, {ThumbRole, "thumb"},
            {DetailRole, "detail"}, {ProgressRole, "progress"}, {DurationRole, "duration"}};
}

QVariant Browser::data(const QModelIndex &i, int role) const
{
    if (!i.isValid() || i.row() >= m_items.size())
        return {};
    const MediaEntry &e = m_items[i.row()];
    switch (role) {
    case KindRole: return int(e.kind);
    case IdRole: return e.id;
    case TitleRole: return e.title;
    case ThumbRole: return e.thumb;
    case DetailRole: return e.detail;
    case ProgressRole: return m_history->progress(e.id);
    case DurationRole: return e.duration;
    }
    return {};
}

void Browser::setSort(const QString &s)
{
    if (s == m_sort)
        return;
    m_sort = s;
    beginResetModel();
    sortItems(m_items);
    endResetModel();
    emit sortChanged();
}

void Browser::sortItems(QVector<MediaEntry> &v) const
{
    QCollator c;
    c.setNumericMode(true); // episode 2 before episode 10
    c.setCaseSensitivity(Qt::CaseInsensitive);
    std::stable_sort(v.begin(), v.end(), [&](const MediaEntry &a, const MediaEntry &b) {
        const bool fa = a.kind == MediaEntry::Folder, fb = b.kind == MediaEntry::Folder;
        if (fa != fb)
            return fa;
        if (m_sort == "newest" && a.modified != b.modified)
            return a.modified > b.modified;
        if (m_sort == "largest" && a.size != b.size)
            return a.size > b.size;
        return c.compare(a.title, b.title) < 0;
    });
}

void Browser::open(const QString &uri)
{
    const int gen = ++m_generation;
    beginResetModel();
    m_items.clear();
    endResetModel();
    m_uri = uri;
    m_error.clear();
    m_loading = true;
    m_mostlyAudio = false;
    emit stateChanged();

    QPointer<Browser> self(this);
    if (uri.startsWith("dlna://")) {
        m_dlna->browse(uri, [self, gen] { return self && self->m_generation == gen; },
                       [this](const QVector<MediaEntry> &items, const QString &error, bool done) {
                           add(items, error, done);
                       });
        return;
    }
    // Off the main thread: a sleeping NAS can take many seconds to answer.
    QThreadPool::globalInstance()->start([self, uri, gen, app = QCoreApplication::instance()] {
        Listing l = listFolder(uri);
        QMetaObject::invokeMethod(app, [self, gen, l = std::move(l)] {
            if (self && self->m_generation == gen)
                self->add(l.items, l.error, true);
        }, Qt::QueuedConnection);
    });
}

void Browser::add(QVector<MediaEntry> items, const QString &error, bool done)
{
    if (!items.isEmpty()) {
        const bool first = m_items.isEmpty();
        // DLNA pages arrive in the server's own order (albums, seasons), so keep it
        // unless another order was asked for.
        const bool keepOrder = m_uri.startsWith("dlna://") && m_sort == "name";
        if (first || !keepOrder) {
            beginResetModel();
            m_items += items;
            if (!keepOrder)
                sortItems(m_items);
            endResetModel();
        } else {
            beginInsertRows({}, int(m_items.size()), int(m_items.size() + items.size()) - 1);
            m_items += items;
            endInsertRows();
        }
    }
    int audio = 0, visual = 0;
    for (const auto &e : std::as_const(m_items)) {
        audio += e.kind == MediaEntry::Audio;
        visual += e.kind == MediaEntry::Video || e.kind == MediaEntry::Image;
    }
    m_mostlyAudio = audio > visual;
    m_error = error;
    m_loading = !done;
    emit stateChanged();
}

QVariantMap Browser::entry(int row) const
{
    return row >= 0 && row < m_items.size() ? m_items[row].toMap() : QVariantMap();
}

QVariantMap Browser::queueFrom(int row) const
{
    if (row < 0 || row >= m_items.size())
        return {};
    const auto kind = m_items[row].kind;
    QVariantList items;
    int index = 0;
    for (int i = 0; i < m_items.size(); ++i) {
        if (i != row && (kind == MediaEntry::Playlist || m_items[i].kind != kind))
            continue;
        if (i == row)
            index = int(items.size());
        items << m_items[i].toMap();
    }
    return {{"items", items}, {"index", index}};
}

int Browser::rowOf(const QString &id) const
{
    for (int i = 0; i < m_items.size(); ++i)
        if (m_items[i].id == id)
            return i;
    return -1;
}

#ifdef Q_OS_WIN
static Browser::Listing listShares(const QString &server)
{
    Browser::Listing out;
    const std::wstring name = QDir::toNativeSeparators(server).toStdWString();
    DWORD resume = 0, read = 0, total = 0;
    NET_API_STATUS st;
    do {
        SHARE_INFO_1 *info = nullptr;
        st = NetShareEnum(const_cast<wchar_t *>(name.c_str()), 1, reinterpret_cast<LPBYTE *>(&info),
                          MAX_PREFERRED_LENGTH, &read, &total, &resume);
        if (st == NERR_Success || st == ERROR_MORE_DATA) {
            for (DWORD i = 0; i < read; ++i) {
                if ((info[i].shi1_type & 0xff) != STYPE_DISKTREE || (info[i].shi1_type & STYPE_SPECIAL))
                    continue;
                MediaEntry e;
                e.kind = MediaEntry::Folder;
                e.title = QString::fromWCharArray(info[i].shi1_netname);
                e.id = server + '/' + e.title;
                out.items << e;
            }
        } else {
            out.error = st == ERROR_ACCESS_DENIED
                ? Browser::tr("%1 needs a user name and password. Add it again with those filled in.").arg(server.mid(2))
                : Browser::tr("Can't reach %1. Check that it's switched on and on this network.").arg(server.mid(2));
        }
        if (info)
            NetApiBufferFree(info);
    } while (st == ERROR_MORE_DATA);
    return out;
}
#endif

Browser::Listing Browser::listFolder(const QString &path)
{
    Listing out;
#ifdef Q_OS_WIN
    if (path.startsWith("//") && path.count('/') == 2)
        return listShares(path);
#endif
    const QDir dir(path);
    if (!dir.exists()) {
        out.error = tr("Can't open this folder. The drive or network it's on may be disconnected.");
        return out;
    }
    if (!dir.isReadable()) {
        out.error = tr("You don't have permission to open this folder.");
        return out;
    }
    QDirIterator it(path, QDir::AllEntries | QDir::NoDotAndDotDot);
    while (it.hasNext()) {
        it.next();
        const QFileInfo fi = it.fileInfo();
        const QString name = fi.fileName();
        if (fi.isHidden() || name.startsWith('.') || name.startsWith('$'))
            continue;
        MediaEntry e;
        e.id = fi.absoluteFilePath();
        e.modified = fi.lastModified().toMSecsSinceEpoch();
        if (fi.isDir()) {
            if (name == "System Volume Information")
                continue;
            e.kind = MediaEntry::Folder;
            e.title = name;
            e.thumb = Media::thumbUrlFor(e.id);
        } else {
            e.kind = Media::kindForFile(name);
            if (e.kind == MediaEntry::Other)
                continue;
            // Artwork sits beside films everywhere; it isn't something to open.
            static const QStringList art{"folder", "poster", "cover", "fanart", "banner"};
            if (e.kind == MediaEntry::Image && art.contains(fi.completeBaseName().toLower()))
                continue;
            e.title = Media::displayTitle(name);
            e.url = QDir::toNativeSeparators(e.id);
            e.size = fi.size();
            e.detail = Media::formatSize(e.size);
            if (e.kind != MediaEntry::Playlist)
                e.thumb = Media::thumbUrlFor(e.id);
        }
        out.items << e;
    }
    return out;
}
