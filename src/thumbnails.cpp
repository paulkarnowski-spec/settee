#include "thumbnails.h"
#include "media.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QImageReader>
#include <QTemporaryDir>
#include <mpv/client.h>

class ThumbResponse : public QQuickImageResponse
{
public:
    ThumbResponse(Thumbnails *t, QString p) : path(std::move(p)), m_thumbs(t) {}
    ~ThumbResponse() override { m_thumbs->drop(this); }
    QQuickTextureFactory *textureFactory() const override
    {
        // A 1x1 image means "nothing to show" without filling the log with errors.
        QImage i = image;
        if (i.isNull()) {
            i = QImage(1, 1, QImage::Format_ARGB32_Premultiplied);
            i.fill(Qt::transparent);
        }
        return QQuickTextureFactory::textureFactoryForImage(i);
    }
    void cancel() override
    {
        m_thumbs->drop(this);
        finish();
    }
    // Always queued: Qt takes its own lock when it hears finished(), and the
    // worker calls this while holding ours.
    void finish()
    {
        if (!done.exchange(true))
            QMetaObject::invokeMethod(this, [this] { emit finished(); }, Qt::QueuedConnection);
    }
    const QString path;
    QImage image;
    std::atomic<bool> done{false};
private:
    Thumbnails *m_thumbs;
};

QQuickImageResponse *ThumbProvider::requestImageResponse(const QString &id, const QSize &)
{
    auto *r = new ThumbResponse(m_thumbs, Media::pathFromThumbId(id));
    m_thumbs->enqueue(r);
    return r;
}

Thumbnails::Thumbnails(const QString &cacheDir) : m_cache(cacheDir)
{
    QDir().mkpath(cacheDir);
    start(QThread::LowPriority);
}

Thumbnails::~Thumbnails()
{
    m_quit = true;
    m_wake.wakeAll();
    wait();
}

void Thumbnails::enqueue(ThumbResponse *r)
{
    QMutexLocker l(&m_mutex);
    m_queue << r;
    m_wake.wakeAll();
}

void Thumbnails::drop(ThumbResponse *r)
{
    QMutexLocker l(&m_mutex);
    m_queue.removeAll(r);
    if (m_working == r)
        m_working = nullptr; // the worker finishes the file for the cache, then forgets it
}

void Thumbnails::setPaused(bool p)
{
    QMutexLocker l(&m_mutex);
    m_paused = p;
    m_wake.wakeAll();
}

void Thumbnails::run()
{
    while (true) {
        QString path;
        {
            QMutexLocker l(&m_mutex);
            while (!m_quit && (m_queue.isEmpty() || m_paused))
                m_wake.wait(&m_mutex, 500);
            if (m_quit)
                return;
            m_working = m_queue.takeLast();
            path = m_working->path;
        }
        const QImage img = make(path);
        QMutexLocker l(&m_mutex);
        if (m_working) {
            m_working->image = img;
            m_working->finish();
            m_working = nullptr;
        }
    }
}

static QImage readScaled(const QString &file)
{
    QImageReader r(file);
    r.setAutoTransform(true);
    const QSize s = r.size();
    if (s.isValid() && (s.width() > 640 || s.height() > 640))
        r.setScaledSize(s.scaled(640, 640, Qt::KeepAspectRatio));
    return r.read();
}

QImage Thumbnails::make(const QString &path)
{
    const QFileInfo fi(path);
    if (!fi.exists())
        return {};
    if (fi.isDir()) {
        const QDir d(path);
        for (const char *n : {"folder.jpg", "poster.jpg", "cover.jpg", "folder.png", "poster.png", "cover.png"})
            if (d.exists(n))
                return readScaled(d.filePath(n));
        return {};
    }
    const auto kind = Media::kindForFile(path);
    if (kind == MediaEntry::Image)
        return readScaled(path);
    const QString stem = fi.path() + '/' + fi.completeBaseName();
    for (const char *s : {"-thumb.jpg", "-poster.jpg", ".jpg", ".png"})
        if (QFileInfo::exists(stem + s))
            return readScaled(stem + s);
    if (kind != MediaEntry::Video && kind != MediaEntry::Audio)
        return {};

    const QString key = path + '|' + QString::number(fi.size()) + '|'
        + QString::number(fi.lastModified().toMSecsSinceEpoch());
    const QString cached = m_cache + '/'
        + QString::fromLatin1(QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha1).toHex()) + ".jpg";
    // Versions up to December 2026 could leave an empty picture for a film that has one.
    if (QFileInfo(cached).size() == 0) {
        QFile::remove(cached);
        if (QFileInfo::exists(cached + ".none") || !extract(path, cached))
            return {};
    }
    return readScaled(cached);
}

bool Thumbnails::extract(const QString &path, const QString &target, bool hdr)
{
    QTemporaryDir tmp;
    mpv_handle *h = mpv_create();
    if (!h || !tmp.isValid()) {
        if (h)
            mpv_destroy(h);
        return false;
    }
    const std::pair<const char *, QByteArray> opts[] = {
        {"config", "no"}, {"vo", "image"}, {"vo-image-format", "jpg"}, {"vo-image-jpeg-quality", "85"},
        {"vo-image-outdir", tmp.path().toUtf8()}, {"ao", "null"}, {"aid", "no"}, {"sid", "no"},
        {"hwdec", "no"}, {"frames", "1"}, {"start", "12%"}, {"hr-seek", "no"}, {"untimed", "yes"},
        {"vf", hdr ? "lavfi=[scale=w=480:h=-2,zscale=t=linear:npl=203,format=gbrpf32le,zscale=p=bt709,"
                     "tonemap=mobius:desat=0,zscale=t=bt709:m=bt709:r=tv,format=yuv420p]" : "scale=w=480:h=-2"}, {"ytdl", "no"}, {"load-scripts", "no"},
        {"idle", "yes"}, // or mpv may quit before it has been given the file
        {"audio-display", "embedded-first"}, {"autoload-files", "no"}, {"vd-lavc-threads", "2"}};
    for (const auto &[k, v] : opts)
        mpv_set_option_string(h, k, v.constData());
    if (qEnvironmentVariableIsSet("SETTEE_MPV_LOG"))
        mpv_set_option_string(h, "log-file", (qgetenv("SETTEE_MPV_LOG") + (hdr ? ".thumb-hdr" : ".thumb")).constData());
    bool finished = false, foundHdr = false;
    mpv_observe_property(h, 0, "video-params/gamma", MPV_FORMAT_STRING);
    if (mpv_initialize(h) >= 0) {
        const QByteArray file = QDir::toNativeSeparators(path).toUtf8();
        const char *cmd[] = {"loadfile", file.constData(), nullptr};
        mpv_command(h, cmd);
        QElapsedTimer t;
        t.start();
        while (!m_quit && t.elapsed() < 12000) {
            const mpv_event *e = mpv_wait_event(h, 0.2);
            const auto id = e->event_id;
            if (id == MPV_EVENT_PROPERTY_CHANGE) {
                const auto *p = static_cast<mpv_event_property *>(e->data);
                if (p->format == MPV_FORMAT_STRING) {
                    const QByteArray gamma = *static_cast<char **>(p->data);
                    foundHdr |= gamma == "pq" || gamma == "hlg";
                }
            }
            finished = id == MPV_EVENT_END_FILE;
            if (finished || id == MPV_EVENT_SHUTDOWN)
                break;
        }
    }
    mpv_terminate_destroy(h);
    if (m_quit)
        return false;
    // HDR saved as it stands looks grey and washed out. Do it again, properly;
    // if that fails, the grey one is better than nothing.
    if (foundHdr && !hdr && extract(path, target, true))
        return true;
    const auto files = QDir(tmp.path()).entryInfoList({"*.jpg"}, QDir::Files, QDir::Name);
    if (!files.isEmpty())
        return QFile::copy(files.first().filePath(), target);
    if (finished && !hdr) { // no picture in it, and no point in trying again until it changes
        QFile f(target + ".none");
        (void)f.open(QIODevice::WriteOnly);
    }
    return false;
}
