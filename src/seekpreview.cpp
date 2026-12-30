#include "seekpreview.h"
#include <QElapsedTimer>
#include <mpv/client.h>
#include <mpv/render.h>

namespace {
constexpr int kWidth = 480;
constexpr int kOpenMs = 20000, kSeekMs = 6000; // a sleeping NAS, and a slow one
constexpr double kNearEnough = 1.5;            // seconds
constexpr int kKeep = 150;                     // pictures, about half a megabyte each
}

// One film, held open. Lives on the worker thread.
struct SeekPreview::Session
{
    mpv_handle *mpv = nullptr;
    mpv_render_context *render = nullptr;
    const QString url;
    bool loaded = false, failed = false;
    QCache<qint64, QImage> pictures{kKeep};

    Session(const Wanted &w) : url(w.url)
    {
        mpv = mpv_create();
        if (!mpv) {
            failed = true;
            return;
        }
        // Keyframes alone are quick to reach. One decoder thread, because several
        // would each want a frame before the first came out.
        const std::pair<const char *, QByteArray> opts[] = {
            {"config", "no"}, {"vo", "libmpv"}, {"ao", "null"}, {"aid", "no"}, {"sid", "no"},
            {"hwdec", "no"}, {"pause", "yes"}, {"keep-open", "yes"}, {"idle", "yes"}, {"hr-seek", "no"},
            {"start", QByteArray::number(w.seconds, 'f', 2)}, {"vd-lavc-threads", "1"},
            {"vd-lavc-skiploopfilter", "all"}, {"vd-lavc-fast", "yes"},
            {"vf", w.hdr ? "lavfi=[scale=w=480:h=-2,zscale=t=linear:npl=203,format=gbrpf32le,zscale=p=bt709,"
                           "tonemap=mobius:desat=0,zscale=t=bt709:m=bt709:r=tv,format=yuv420p]" : "scale=w=480:h=-2"},
            {"ytdl", "no"}, {"load-scripts", "no"}, {"autoload-files", "no"}, {"audio-display", "no"},
            {"cache", "no"}, {"demuxer-max-bytes", "16MiB"}, {"demuxer-max-back-bytes", "0"}, {"demuxer-readahead-secs", "0"},
            {"network-timeout", "10"}};
        for (const auto &[k, v] : opts)
            mpv_set_option_string(mpv, k, v.constData());
        if (qEnvironmentVariableIsSet("SETTEE_MPV_LOG"))
            mpv_set_option_string(mpv, "log-file", (qgetenv("SETTEE_MPV_LOG") + ".preview").constData());
        mpv_render_param params[] = {{MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_SW)}, {MPV_RENDER_PARAM_INVALID, nullptr}};
        int r = mpv_initialize(mpv);
        if (r >= 0)
            r = mpv_render_context_create(&render, mpv, params);
        if (r < 0) {
            qWarning("seek previews: mpv couldn't start: %s", mpv_error_string(r));
            failed = true;
            return;
        }
        mpv_render_context_set_update_callback(render, [](void *m) { mpv_wakeup(static_cast<mpv_handle *>(m)); }, mpv);
        const QByteArray file = url.toUtf8();
        const char *cmd[] = {"loadfile", file.constData(), nullptr};
        mpv_command(mpv, cmd);
    }
    ~Session()
    {
        if (render)
            mpv_render_context_free(render);
        if (mpv)
            mpv_terminate_destroy(mpv);
    }

    QImage draw()
    {
        int64_t w = 0, h = 0; // as shown, once the pixels' shape is applied
        mpv_get_property(mpv, "dwidth", MPV_FORMAT_INT64, &w);
        mpv_get_property(mpv, "dheight", MPV_FORMAT_INT64, &h);
        if (w <= 0 || h <= 0)
            return {};
        QImage img(kWidth, qBound(16, int(kWidth * h / w), 2 * kWidth), QImage::Format_RGB32);
        int size[] = {img.width(), img.height()}, now = 0;
        size_t stride = size_t(img.bytesPerLine());
        mpv_render_param p[] = {{MPV_RENDER_PARAM_SW_SIZE, size},
            {MPV_RENDER_PARAM_SW_FORMAT, const_cast<char *>("bgr0")}, // RGB32 as it lies in memory
            {MPV_RENDER_PARAM_SW_STRIDE, &stride}, {MPV_RENDER_PARAM_SW_POINTER, img.bits()},
            {MPV_RENDER_PARAM_BLOCK_FOR_TARGET_TIME, &now}, {MPV_RENDER_PARAM_INVALID, nullptr}};
        return mpv_render_context_render(render, p) < 0 ? QImage() : img;
    }

    // The keyframe before `seconds`, or with `exact` the very frame. Null if it never comes.
    template<typename Stop> QImage fetch(double seconds, bool exact, Stop stop)
    {
        const bool opening = !loaded;
        if (!opening) {
            const QByteArray at = QByteArray::number(seconds, 'f', 2);
            const char *cmd[] = {"seek", at.constData(), exact ? "absolute+exact" : "absolute+keyframes", nullptr};
            if (mpv_command(mpv, cmd) < 0)
                return {};
        }
        QImage img;
        bool there = false;
        QElapsedTimer t;
        t.start();
        while (!stop() && t.elapsed() < (opening ? kOpenMs : kSeekMs)) {
            const mpv_event *e = mpv_wait_event(mpv, 0.1);
            const auto id = e->event_id;
            if (id == MPV_EVENT_END_FILE || id == MPV_EVENT_SHUTDOWN) {
                if (id == MPV_EVENT_END_FILE)
                    qWarning("seek previews: %s", mpv_error_string(static_cast<mpv_event_end_file *>(e->data)->error));
                failed = true; // can't be opened, or isn't something we can look around in
                return {};
            }
            there |= id == MPV_EVENT_PLAYBACK_RESTART;
            if (mpv_render_context_update(render) & MPV_RENDER_UPDATE_FRAME)
                if (const QImage i = draw(); !i.isNull())
                    img = i;
            if (there && !img.isNull()) {
                loaded = true;
                return img;
            }
        }
        if (!stop())
            qWarning("seek previews: gave up waiting (%s, %s)", there ? "arrived" : "never arrived", img.isNull() ? "no picture" : "picture");
        failed |= opening && !stop();
        return {};
    }
};

// Whether what was fetched is from too long before what was asked for.
static bool farFrom(mpv_handle *h, double seconds)
{
    double at = 0;
    return mpv_get_property(h, "time-pos", MPV_FORMAT_DOUBLE, &at) >= 0 && seconds - at > kNearEnough;
}

SeekPreview::SeekPreview(QObject *parent) : QThread(parent) {}

SeekPreview::~SeekPreview()
{
    {
        QMutexLocker l(&m_mutex);
        m_quit = true;
        m_wake.wakeAll();
    }
    wait();
}

void SeekPreview::request(const QString &url, bool hdr, double seconds, double duration)
{
    QMutexLocker l(&m_mutex);
    // Neighbouring points on the bar share a picture.
    m_wanted = {url, hdr, qMax(0.0, seconds), qMax(2.0, duration / 900)};
    m_wake.wakeAll();
    l.unlock();
    if (!isRunning())
        start();
}

void SeekPreview::close()
{
    {
        QMutexLocker l(&m_mutex);
        m_wanted = {};
        m_latest = {};
        m_wake.wakeAll();
    }
    if (m_shown) {
        m_shown = 0;
        emit changed();
    }
}

QImage SeekPreview::latest() const
{
    QMutexLocker l(&m_mutex);
    return m_latest;
}

void SeekPreview::deliver(const QString &url, const QImage &image)
{
    QMetaObject::invokeMethod(this, [this, url, image] {
        {
            QMutexLocker l(&m_mutex);
            if (m_wanted.url != url)
                return; // too late
            m_latest = image;
        }
        m_shown = ++m_serial;
        m_aspect = double(image.width()) / image.height();
        emit changed();
    }, Qt::QueuedConnection);
}

void SeekPreview::run()
{
    std::unique_ptr<Session> s;
    while (true) {
        Wanted w;
        {
            QMutexLocker l(&m_mutex);
            while (!m_quit && m_wanted.seconds < 0 && (!s || s->url == m_wanted.url))
                m_wake.wait(&m_mutex);
            if (m_quit)
                break;
            w = m_wanted;
            m_wanted.seconds = -1;
        }
        if (s && s->url != w.url)
            s.reset();
        if (w.seconds < 0 || w.url.isEmpty())
            continue;
        QElapsedTimer t;
        t.start();
        const bool opening = !s;
        const auto stop = [&] { QMutexLocker l(&m_mutex); return m_quit || m_wanted.url != w.url; };
        const qint64 slot = qRound64(w.seconds / w.step);
        w.seconds = double(slot) * w.step;
        if (opening)
            s = std::make_unique<Session>(w);
        if (s->failed)
            continue;
        if (const QImage *known = s->pictures.object(slot)) {
            deliver(w.url, *known);
            continue;
        }
        QImage img = s->fetch(w.seconds, false, stop);
        if (opening && s->failed && w.hdr && !stop()) {
            // Washed-out colours are better than nothing, if this system can't convert them.
            w.hdr = false;
            s.reset();
            s = std::make_unique<Session>(w);
            if (!s->failed)
                img = s->fetch(w.seconds, false, stop);
        }
        if (opening)
            qInfo(img.isNull() ? "seek previews: none for this film (%lld ms)" : "seek previews: first picture after %lld ms", t.elapsed());
        else if (qEnvironmentVariableIsSet("SETTEE_MPV_LOG"))
            qInfo("seek previews: %.0f s after %lld ms", w.seconds, t.elapsed());
        if (img.isNull())
            continue;
        deliver(w.url, img);
        // Keyframes can be ten seconds apart. If nobody has moved on, get closer.
        if (farFrom(s->mpv, w.seconds)) {
            img = s->fetch(w.seconds, true, [&] { QMutexLocker l(&m_mutex); return m_quit || m_wanted.url != w.url || m_wanted.seconds >= 0; });
            if (qEnvironmentVariableIsSet("SETTEE_MPV_LOG"))
                qInfo("seek previews: exactly %.0f s after %lld ms%s", w.seconds, t.elapsed(), img.isNull() ? ", given up" : "");
            if (img.isNull())
                continue;
            deliver(w.url, img);
        }
        s->pictures.insert(slot, new QImage(img));
    }
}
