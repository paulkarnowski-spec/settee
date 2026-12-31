#include "player.h"
#include "history.h"
#include "rtx.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QStandardPaths>
#include <cmath>
#include <stdexcept>

constexpr quint64 kRtxReply = 1;

static QVariant toVariant(const mpv_node &n)
{
    switch (n.format) {
    case MPV_FORMAT_STRING: return QString::fromUtf8(n.u.string);
    case MPV_FORMAT_FLAG: return bool(n.u.flag);
    case MPV_FORMAT_INT64: return qlonglong(n.u.int64);
    case MPV_FORMAT_DOUBLE: return n.u.double_;
    case MPV_FORMAT_NODE_ARRAY: {
        QVariantList l;
        for (int i = 0; i < n.u.list->num; ++i)
            l << toVariant(n.u.list->values[i]);
        return l;
    }
    case MPV_FORMAT_NODE_MAP: {
        QVariantMap m;
        for (int i = 0; i < n.u.list->num; ++i)
            m.insert(QString::fromUtf8(n.u.list->keys[i]), toVariant(n.u.list->values[i]));
        return m;
    }
    default: return {};
    }
}

Player::Player(History *history, const QString &configDir, QObject *parent)
    : QObject(parent), m_history(history)
{
    mpv_handle *h = mpv_create();
    if (!h)
        throw std::runtime_error("mpv could not be started");
    m_mpv = std::shared_ptr<mpv_handle>(h, mpv_terminate_destroy);

    auto opt = [h](const char *k, const QByteArray &v) { mpv_set_option_string(h, k, v.constData()); };
    opt("vo", "libmpv");
    // An mpv.conf in our own folder lets people tune anything we don't expose.
    QDir().mkpath(configDir + "/mpv");
    opt("config-dir", (configDir + "/mpv").toUtf8());
    opt("config", "yes");
    opt("hwdec", "auto-safe");
    opt("idle", "yes");
    opt("ytdl", "yes"); // only does anything when yt-dlp is installed
    opt("osd-level", "0");
    opt("sub-auto", "fuzzy");
    opt("audio-file-auto", "fuzzy");
    opt("volume-max", "130");
    opt("audio-client-name", "Settee");
    opt("image-display-duration", "inf");
    opt("network-timeout", "20");
    opt("resume-playback", "no");
    // Resume from the keyframe before the saved place. Getting to the exact spot means
    // decoding everything in between, which over a network can take many seconds.
    // Our own seeks ask for exactness themselves.
    opt("hr-seek", "no");
    opt("screenshot-directory", QStandardPaths::writableLocation(QStandardPaths::PicturesLocation).toUtf8());
    if (qEnvironmentVariableIsSet("SETTEE_MPV_LOG"))
        opt("log-file", qgetenv("SETTEE_MPV_LOG"));
    if (mpv_initialize(h) < 0)
        throw std::runtime_error("mpv could not be initialised");

    mpv_observe_property(h, 0, "time-pos", MPV_FORMAT_DOUBLE);
    mpv_observe_property(h, 0, "duration", MPV_FORMAT_DOUBLE);
    mpv_observe_property(h, 0, "volume", MPV_FORMAT_DOUBLE);
    mpv_observe_property(h, 0, "speed", MPV_FORMAT_DOUBLE);
    mpv_observe_property(h, 0, "pause", MPV_FORMAT_FLAG);
    mpv_observe_property(h, 0, "mute", MPV_FORMAT_FLAG);
    mpv_observe_property(h, 0, "paused-for-cache", MPV_FORMAT_FLAG);
    mpv_observe_property(h, 0, "seeking", MPV_FORMAT_FLAG);
    mpv_observe_property(h, 0, "video-params/gamma", MPV_FORMAT_STRING);
    mpv_observe_property(h, 0, "track-list", MPV_FORMAT_NODE);
    mpv_observe_property(h, 0, "chapter-list", MPV_FORMAT_NODE);
    mpv_observe_property(h, 0, "video-params/w", MPV_FORMAT_INT64);
    mpv_request_log_messages(h, "warn"); // the only place the RTX filter says what the driver refused
    // Several things settle at once when a film starts or the screen changes mode.
    m_rtxTimer.setSingleShot(true);
    m_rtxTimer.setInterval(300);
    connect(&m_rtxTimer, &QTimer::timeout, this, &Player::applyRtx);
    m_startTimer.setInterval(1000);
    connect(&m_startTimer, &QTimer::timeout, this, &Player::checkStart);
    mpv_set_wakeup_callback(h, [](void *self) {
        QMetaObject::invokeMethod(static_cast<Player *>(self), &Player::drainEvents, Qt::QueuedConnection);
    }, this);
}

Player::~Player()
{
    remember();
    mpv_set_wakeup_callback(m_mpv.get(), nullptr, nullptr);
}

QVariantMap Player::current() const
{
    return m_index >= 0 && m_index < m_queue.size() ? m_queue[m_index].toMap() : QVariantMap();
}

QVariantList Player::queue() const
{
    QVariantList l;
    for (const auto &e : m_queue)
        l << e.toMap();
    return l;
}

void Player::play(const QVariantList &items, int index, bool resume)
{
    QVector<MediaEntry> q;
    for (const auto &v : items)
        q << MediaEntry::fromMap(v.toMap());
    if (index < 0 || index >= q.size())
        return;
    remember();
    m_queue = q;
    m_index = index;
    m_resume = resume;
    load();
}

void Player::playUrl(const QString &url)
{
    MediaEntry e;
    const QFileInfo fi(url);
    if (fi.exists()) {
        e.url = QDir::toNativeSeparators(fi.absoluteFilePath());
        e.id = fi.absoluteFilePath();
        e.title = Media::displayTitle(fi.fileName());
        e.kind = Media::kindForFile(fi.fileName());
        e.thumb = Media::thumbUrlFor(e.id);
    } else {
        const QUrl u(url);
        e.url = e.id = url;
        e.title = u.fileName().isEmpty() ? u.host() : u.fileName();
        e.kind = MediaEntry::Video;
    }
    play({e.toMap()}, 0);
}

void Player::jump(int index)
{
    if (index < 0 || index >= m_queue.size())
        return;
    remember();
    m_index = index;
    m_resume = true;
    load();
}

void Player::load()
{
    const MediaEntry &e = m_queue[m_index];
    m_loaded = m_started = false;
    m_startPosition = -1;
    m_startTicks = 0;
    m_startNote.clear();
    m_startTimer.start();
    m_position = 0;
    m_duration = e.duration;
    m_lastSaved = 0;
    m_tracks.clear();
    m_chapters.clear();
    if (!m_active) {
        m_active = true;
        emit activeChanged();
    }
    emit currentChanged();
    emit tracksChanged();
    emit chaptersChanged();
    emit positionChanged();
    emit durationChanged();
    emit bufferingChanged();
    if (!m_renderReady)
        return;

    clearRtx(); // it was made for the last film's size
    const double at = m_resume ? m_history->resumePosition(e.id) : 0;
    mpv_set_property_string(m_mpv.get(), "start", at > 0 ? QByteArray::number(at, 'f', 2).constData() : "none");
    for (const char *p : {"aid", "sid", "vid"})
        mpv_set_property_string(m_mpv.get(), p, m_subtitlesOff && *p == 's' ? "no" : "auto");
    for (const char *p : {"sub-delay", "audio-delay"})
        mpv_set_property_string(m_mpv.get(), p, "0");
    set("pause", false);
    command({"loadfile", e.url, "replace"});
}

void Player::setRenderReady()
{
    if (m_renderReady) {
        // mpv dropped the picture when the last renderer went; ask for it back.
        // It was on "auto" all along, so mpv would take that alone for no change.
        clearRtx(); // it belonged to the old window's graphics device
        if (m_active && m_loaded && get("vid").toInt() == 0) {
            set("vid", "no");
            set("vid", "auto");
        }
        m_rtxTimer.start();
        return;
    }
    m_renderReady = true;
    if (m_active)
        load();
}

void Player::setHdrOutput(bool hdr, double peak)
{
    set("target-trc", hdr ? "pq" : "auto");
    set("target-prim", hdr ? "bt.2020" : "auto");
    // For a screen dimmer than the film, bring down the highlights only; the
    // default curve darkens shadows and faces as well.
    set("tone-mapping", hdr ? "bt.2390" : "auto");
    set("target-peak", hdr ? QString::number(qRound(peak)) : QString("auto"));
    m_hdrOutput = hdr;
    m_rtxTimer.start();
}

bool Player::isFilm() const
{
    return m_active && m_hasVideo && m_index >= 0 && m_queue[m_index].kind == MediaEntry::Video;
}

bool Player::wantsRtxHdr() const
{
    return m_rtxOffered && m_rtxHdr && !m_rtxHdrRefused && !m_rtxFailed && m_sdrVideo && isFilm();
}

void Player::setRtxOffered(bool on)
{
    if (on == m_rtxOffered)
        return;
    m_rtxOffered = on;
    emit rtxChanged();
    m_rtxTimer.start();
}

void Player::setRtxUpscale(bool on)
{
    if (on == m_rtxUpscale)
        return;
    m_rtxUpscale = on;
    m_rtxUpscaleRefused = m_rtxFailed = false; // have another go
    emit rtxChanged();
    m_rtxTimer.start();
}

void Player::setRtxHdr(bool on)
{
    if (on == m_rtxHdr)
        return;
    m_rtxHdr = on;
    m_rtxHdrRefused = m_rtxFailed = false;
    emit rtxChanged();
    m_rtxTimer.start();
}

void Player::setScreenSize(const QSize &pixels)
{
    if (pixels == m_screenSize)
        return;
    m_screenSize = pixels;
    m_rtxTimer.start();
}

QSize Player::videoSize() const
{
    return {get("video-params/dw").toInt(), get("video-params/dh").toInt()};
}

void Player::applyRtx()
{
    const QSize size = videoSize();
    if (!m_active || !m_started || size.isEmpty()) // it will be called again when there's a picture
        return;
    QString want;
    if (m_rtxOffered && !m_rtxFailed && isFilm())
        want = Rtx::filter({m_rtxUpscale && !m_rtxUpscaleRefused, m_rtxHdr && !m_rtxHdrRefused},
                           {size, m_hdrVideo}, m_screenSize, m_hdrOutput);
    if (want == m_rtxFilter)
        return;
    if (want.isEmpty()) {
        clearRtx();
        return;
    }
    // Added to a film that's already playing: if it can't be, mpv carries on without it,
    // where a filter that was there from the start would cost us the picture.
    m_rtxFilter = want;
    const QByteArray arg = "@rtx:" + want.toUtf8();
    const char *cmd[] = {"vf", "add", arg.constData(), nullptr};
    mpv_command_async(m_mpv.get(), kRtxReply, cmd);
    emit rtxChanged();
}

// A film that has loaded, has data waiting and isn't paused should be moving. If it
// isn't after a few seconds, do what a person would: seek to where it already is. Once.
void Player::checkStart()
{
    if (!m_active) {
        m_startTimer.stop();
        return;
    }
    if (!m_loaded || m_paused || m_cachePause)
        return;
    const double at = get("time-pos").toDouble();
    // Until something is shown this is only where mpv is heading, not where it is.
    const bool moving = m_started && m_startPosition >= 0 && at - m_startPosition > 0.2;
    m_startPosition = m_started ? at : -1;
    if (moving || m_queue[m_index].kind == MediaEntry::Image) {
        m_startTimer.stop();
        return;
    }
    if (++m_startTicks < 5 || (get("demuxer-cache-duration").toDouble() < 3 && !get("demuxer-cache-idle").toBool()))
        return;
    m_startTimer.stop();
    m_startNote = tr("It had stopped at %1 s, so Settee started it again (%2, filter: %3)").arg(at, 0, 'f', 1)
        .arg(!m_started ? tr("no picture yet") : m_seeking ? tr("seeking") : tr("not moving"), m_rtxFilter.isEmpty() ? tr("none") : m_rtxFilter);
    qWarning("%s", qPrintable(m_startNote));
    command({"seek", QString::number(at), "absolute+keyframes"});
}

void Player::clearRtx()
{
    m_rtxFailed = false;
    if (!m_rtxFilter.isEmpty()) {
        m_rtxFilter.clear();
        const char *cmd[] = {"vf", "remove", "@rtx", nullptr};
        mpv_command(m_mpv.get(), cmd);
    }
    emit rtxChanged();
}

QString Player::rtxStatus() const
{
    if (!m_rtxUpscale && !m_rtxHdr)
        return tr("Off.");
    if (m_rtxFailed)
        return tr("The graphics card couldn't start it, so the film is playing without it.");
    QStringList s;
    const QSize size = videoSize();
    if (m_rtxUpscale) {
        const double scale = Rtx::scaleFor({size, m_hdrVideo}, m_screenSize);
        if (m_rtxUpscaleRefused)
            s << tr("NVIDIA's driver refused upscaling.");
        else if (m_hdrVideo)
            s << tr("Upscaling is only used for ordinary video, not HDR.");
        else if (scale == 1)
            s << tr("This video doesn't need upscaling here.");
        else if (m_rtxFilter.contains("scale="))
            s << tr("Asking for upscaling from %1 × %2 to %3 × %4. Super resolution must also be on in the NVIDIA app.")
                     .arg(size.width()).arg(size.height()).arg(qRound(size.width() * scale)).arg(qRound(size.height() * scale));
    }
    if (m_rtxHdr) {
        if (m_rtxHdrRefused)
            s << tr("NVIDIA's driver refused RTX HDR.");
        else if (m_hdrVideo)
            s << tr("The film is HDR already, so RTX HDR isn't needed.");
        else if (m_rtxFilter.contains("true-hdr"))
            s << tr("Asking for ordinary video to be turned into HDR.");
        else if (!m_hdrOutput)
            s << tr("RTX HDR only works while Settee is showing HDR, which it isn't now.");
    }
    return s.join(' ');
}

void Player::hold(bool on)
{
    if (on && m_active && !m_paused) {
        m_held = true;
        set("pause", true);
    } else if (!on && m_held) {
        m_held = false;
        set("pause", false);
    }
}

void Player::remember()
{
    if (m_active && m_loaded && m_duration > 0 && m_index >= 0) {
        m_history->record(m_queue[m_index], m_position, m_duration);
        m_lastSaved = m_position;
    }
}

void Player::leave()
{
    m_active = false;
    m_loaded = false;
    m_held = false;
    emit activeChanged();
    emit bufferingChanged();
}

void Player::stop()
{
    if (!m_active)
        return;
    remember();
    leave();
    command({"stop"});
}

void Player::togglePause()
{
    m_held = false;
    set("pause", !m_paused);
}

void Player::seek(double s)
{
    if (m_loaded)
        command({"seek", QString::number(s), "relative+exact"});
}

void Player::seekTo(double s)
{
    if (m_loaded)
        command({"seek", QString::number(s), "absolute+exact"});
}

void Player::next()
{
    if (m_index + 1 < m_queue.size())
        jump(m_index + 1);
}

void Player::previous()
{
    // Like every CD player: back to the start first, then to the one before.
    if (m_position > 5 || m_index <= 0)
        seekTo(0);
    else
        jump(m_index - 1);
}

void Player::setVolume(double v) { set("volume", qBound(0.0, v, 130.0)); }
void Player::toggleMute() { set("mute", !m_muted); }

void Player::selectTrack(const QString &type, int id)
{
    const QString p = type == "audio" ? "aid" : type == "sub" ? "sid" : "vid";
    set(p, id > 0 ? QString::number(id) : QString("no"));
}

void Player::cycle(const QString &property) { command({"cycle", property}); }

void Player::set(const QString &property, const QVariant &value)
{
    const QByteArray k = property.toUtf8();
    QByteArray v = value.toString().toUtf8();
    if (value.typeId() == QMetaType::Bool)
        v = value.toBool() ? "yes" : "no";
    const int r = mpv_set_property_string(m_mpv.get(), k.constData(), v.constData());
    if (r < 0)
        qWarning("mpv: setting %s to %s: %s", k.constData(), v.constData(), mpv_error_string(r));
}

QVariant Player::get(const QString &property) const
{
    mpv_node n;
    if (mpv_get_property(m_mpv.get(), property.toUtf8().constData(), MPV_FORMAT_NODE, &n) < 0)
        return {};
    const QVariant v = toVariant(n);
    mpv_free_node_contents(&n);
    return v;
}

void Player::command(const QStringList &args)
{
    QList<QByteArray> bytes;
    for (const auto &a : args)
        bytes << a.toUtf8();
    QVector<const char *> argv;
    for (const auto &b : bytes)
        argv << b.constData();
    argv << nullptr;
    mpv_command_async(m_mpv.get(), 0, argv.data());
}

QVariantList Player::mediaDetails() const
{
    QVariantList out;
    auto add = [&](const QString &label, QStringList parts) {
        parts.removeAll(QString());
        if (!parts.isEmpty())
            out << QVariantMap{{"label", label}, {"detail", parts.join("  ·  ")}};
    };
    auto rate = [&](const char *p) {
        const double b = get(p).toDouble();
        return b <= 0 ? QString() : b < 1e6 ? tr("%1 kbit/s").arg(qRound(b / 1000)) : tr("%1 Mbit/s").arg(b / 1e6, 0, 'f', 1);
    };
    auto track = [&](const QString &type) {
        for (const auto &t : m_tracks)
            if (t.toMap()["type"] == type && t.toMap()["selected"].toBool())
                return t.toMap();
        return QVariantMap();
    };

    if (const int h = get("video-params/h").toInt()) {
        const double fps = get("container-fps").toDouble();
        add(tr("Picture"), {QString("%1 × %2").arg(get("video-params/w").toInt()).arg(h),
            fps > 0 ? QString::number(fps, 'f', std::abs(fps - std::round(fps)) < 0.01 ? 0 : 3) + " fps" : QString(),
            rate("video-bitrate")});

        const QString gamma = get("video-params/gamma").toString();
        QString format = gamma == "pq" ? "HDR10" : gamma == "hlg" ? "HLG" : tr("Standard (SDR)");
        if (const int dolby = track("video")["dolby-vision-profile"].toInt())
            format = tr("Dolby Vision profile %1").arg(dolby);
        // With hardware decoding the plain name only says which API it came from.
        QString pixels = get("video-params/hw-pixelformat").toString();
        if (pixels.isEmpty())
            pixels = get("video-params/pixelformat").toString();
        const int bits = pixels.contains("p12") || pixels.contains("p012") ? 12
            : pixels.contains("p10") || pixels.contains("p010") || pixels.contains("p210") ? 10 : 8;
        add(tr("Colour"), {format, tr("%1-bit").arg(bits), get("video-params/primaries").toString().toUpper()});

        if (gamma == "pq" || gamma == "hlg") {
            const double peak = get("video-params/max-luma").toDouble(), cll = get("video-params/max-cll").toDouble();
            add(tr("Made for"), {peak > 0 && peak < 10000 ? tr("Screens up to %1 nits").arg(qRound(peak)) : tr("Brightness not stated in the file"),
                                 cll > 0 ? tr("brightest point %1 nits").arg(qRound(cll)) : QString()});
        }
        const QString hw = get("hwdec-current").toString();
        add(tr("Video format"), {get("video-codec").toString(),
            hw.isEmpty() || hw == "no" ? tr("decoded by the processor") : tr("decoded by the graphics card (%1)").arg(hw)});
    }
    if (!track("audio").isEmpty()) {
        const int hz = get("audio-params/samplerate").toInt();
        add(tr("Sound"), {get("audio-codec").toString(), get("audio-params/hr-channels").toString(),
                          hz ? QString("%1 kHz").arg(hz / 1000.0) : QString(), rate("audio-bitrate")});
        const QString sent = get("audio-out-params/format").toString();
        if (!sent.isEmpty())
            add(tr("Sound output"), {sent.startsWith("spdif") ? tr("Passed to the receiver untouched") : tr("Decoded by Settee"),
                                     get("audio-out-params/hr-channels").toString()});
    }
    const double size = get("file-size").toDouble();
    add(tr("File"), {current()["title"].toString(), get("file-format").toString(),
                     size > 0 ? QLocale().formattedDataSize(qint64(size)) : QString()});
    if (!m_startNote.isEmpty())
        add(tr("Slow start"), {m_startNote});
    add(tr("Location"), {current()["url"].toString()});
    return out;
}

void Player::drainEvents()
{
    while (true) {
        const mpv_event *e = mpv_wait_event(m_mpv.get(), 0);
        if (e->event_id == MPV_EVENT_NONE)
            return;
        switch (e->event_id) {
        case MPV_EVENT_PROPERTY_CHANGE:
            onProperty(static_cast<mpv_event_property *>(e->data));
            break;
        case MPV_EVENT_START_FILE:
            m_entryId = static_cast<mpv_event_start_file *>(e->data)->playlist_entry_id;
            m_started = false;
            break;
        case MPV_EVENT_PLAYBACK_RESTART:
            if (!m_active || m_started)
                break;
            m_started = true;
            emit bufferingChanged();
            m_rtxTimer.start(); // not before: mpv would be changing filters while still finding its place
            break;
        case MPV_EVENT_FILE_LOADED:
            if (!m_active)
                break;
            m_loaded = true;
            for (const QString &s : m_queue[m_index].subtitles)
                command({"sub-add", s, "auto"});
            emit bufferingChanged();
            break;
        case MPV_EVENT_END_FILE:
            onEnded(static_cast<mpv_event_end_file *>(e->data));
            break;
        case MPV_EVENT_COMMAND_REPLY:
            if (e->reply_userdata == kRtxReply && e->error < 0 && !m_rtxFilter.isEmpty()) {
                m_rtxFilter.clear();
                m_rtxFailed = true;
                qWarning("RTX Video couldn't be started");
                emit rtxChanged();
            }
            break;
        case MPV_EVENT_LOG_MESSAGE: {
            const QByteArray text = static_cast<mpv_event_log_message *>(e->data)->text;
            bool *refused = text.contains("Failed to enable NVIDIA RTX Super Resolution") ? &m_rtxUpscaleRefused
                : text.contains("NVIDIA RTX Video HDR not supported") || text.contains("Failed to enable NVIDIA RTX Video HDR")
                ? &m_rtxHdrRefused : nullptr;
            if (refused && !*refused) {
                *refused = true;
                emit rtxChanged();
                m_rtxTimer.start();
            }
            break;
        }
        default:
            break;
        }
    }
}

void Player::onEnded(const mpv_event_end_file *e)
{
    // A stale END_FILE for something we already replaced must not skip ahead.
    if (!m_active || e->playlist_entry_id != m_entryId)
        return;
    if (e->reason != MPV_END_FILE_REASON_EOF && e->reason != MPV_END_FILE_REASON_ERROR)
        return;
    // A playlist file (.m3u) expands inside mpv, which then moves on by itself.
    if (get("playlist-pos").toInt() >= 0 && get("playlist-count").toInt() > 1
        && get("playlist-pos").toInt() < get("playlist-count").toInt() - 1)
        return;

    if (e->reason == MPV_END_FILE_REASON_ERROR) {
        const QString title = m_queue[m_index].title;
        const QString why = QString::fromUtf8(mpv_error_string(e->error));
        leave();
        emit failed(tr("Couldn't play “%1” (%2).").arg(title, why));
        return;
    }
    m_position = m_duration;
    remember();
    if (m_index + 1 < m_queue.size() && m_autoplayNext) {
        m_index++;
        m_resume = true;
        load();
    } else {
        leave();
        emit finished();
    }
}

void Player::onProperty(const mpv_event_property *p)
{
    const QByteArray name = p->name;
    const bool has = p->format != MPV_FORMAT_NONE;
    const double d = has && p->format == MPV_FORMAT_DOUBLE ? *static_cast<double *>(p->data) : 0;
    const bool f = has && p->format == MPV_FORMAT_FLAG && *static_cast<int *>(p->data);

    if (name == "time-pos") {
        if (!has || !m_loaded || std::abs(d - m_position) < 0.1)
            return;
        m_position = d;
        emit positionChanged();
        if (std::abs(m_position - m_lastSaved) > 15) // survives a crash or power cut
            remember();
    } else if (name == "duration") {
        if (has && d != m_duration) {
            m_duration = d;
            emit durationChanged();
        }
    } else if (name == "volume") {
        m_volume = d;
        emit volumeChanged();
    } else if (name == "mute") {
        m_muted = f;
        emit volumeChanged();
    } else if (name == "speed") {
        m_speed = d;
        emit speedChanged();
    } else if (name == "pause") {
        m_paused = f;
        emit pausedChanged();
    } else if (name == "paused-for-cache") {
        m_cachePause = f;
        emit bufferingChanged();
    } else if (name == "seeking") {
        m_seeking = f;
        emit bufferingChanged();
    } else if (name == "video-params/gamma") {
        const QByteArray g = has ? *static_cast<char **>(p->data) : "";
        const bool hdr = g == "pq" || g == "hlg";
        m_sdrVideo = !g.isEmpty() && !hdr;
        if (hdr != m_hdrVideo) {
            m_hdrVideo = hdr;
            emit hdrVideoChanged();
        }
        emit rtxChanged();
        m_rtxTimer.start();
    } else if (name == "video-params/w") {
        m_rtxTimer.start();
    } else if (name == "track-list" && has) {
        m_tracks.clear();
        m_hasVideo = false;
        for (const auto &v : toVariant(*static_cast<mpv_node *>(p->data)).toList()) {
            const auto m = v.toMap();
            m_tracks << m;
            if (m["type"] == "video" && !m["albumart"].toBool())
                m_hasVideo = true;
        }
        emit tracksChanged();
        emit rtxChanged();
    } else if (name == "chapter-list" && has) {
        m_chapters = toVariant(*static_cast<mpv_node *>(p->data)).toList();
        emit chaptersChanged();
    }
}
