#pragma once
#include "media.h"
#include <QObject>
#include <QVariant>
#include <memory>
#include <mpv/client.h>

class History;

// Owns the mpv core and the play queue. MpvItem draws what it decodes.
class Player : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
    Q_PROPERTY(bool paused READ paused NOTIFY pausedChanged)
    Q_PROPERTY(bool buffering READ buffering NOTIFY bufferingChanged)
    Q_PROPERTY(bool hdrVideo READ hdrVideo NOTIFY hdrVideoChanged)
    Q_PROPERTY(bool hasVideo READ hasVideo NOTIFY tracksChanged)
    Q_PROPERTY(double position READ position NOTIFY positionChanged)
    Q_PROPERTY(double duration READ duration NOTIFY durationChanged)
    Q_PROPERTY(double volume READ volume NOTIFY volumeChanged)
    Q_PROPERTY(bool muted READ muted NOTIFY volumeChanged)
    Q_PROPERTY(double speed READ speed NOTIFY speedChanged)
    Q_PROPERTY(QVariantList tracks READ tracks NOTIFY tracksChanged)
    Q_PROPERTY(QVariantList chapters READ chapters NOTIFY chaptersChanged)
    Q_PROPERTY(QVariantMap current READ current NOTIFY currentChanged)
    Q_PROPERTY(QVariantList queue READ queue NOTIFY currentChanged)
    Q_PROPERTY(int queueIndex READ queueIndex NOTIFY currentChanged)
    Q_PROPERTY(int queueSize READ queueSize NOTIFY currentChanged)
    Q_PROPERTY(bool autoplayNext MEMBER m_autoplayNext)
    Q_PROPERTY(bool subtitlesOff MEMBER m_subtitlesOff)
public:
    explicit Player(History *history, const QString &configDir, QObject *parent = nullptr);
    ~Player() override;

    std::shared_ptr<mpv_handle> handle() const { return m_mpv; }
    bool active() const { return m_active; }
    bool paused() const { return m_paused; }
    bool buffering() const { return m_active && (!m_loaded || m_cachePause); }
    bool hasVideo() const { return m_hasVideo; }
    bool hdrVideo() const { return m_hdrVideo; }
    double position() const { return m_position; }
    double duration() const { return m_duration; }
    double volume() const { return m_volume; }
    bool muted() const { return m_muted; }
    double speed() const { return m_speed; }
    QVariantList tracks() const { return m_tracks; }
    QVariantList chapters() const { return m_chapters; }
    QVariantMap current() const;
    QVariantList queue() const;
    int queueIndex() const { return m_index; }
    int queueSize() const { return int(m_queue.size()); }

    Q_INVOKABLE void play(const QVariantList &items, int index, bool resume = true);
    Q_INVOKABLE void playUrl(const QString &url);
    Q_INVOKABLE void jump(int index);
    Q_INVOKABLE void stop();
    Q_INVOKABLE void togglePause();
    Q_INVOKABLE void seek(double seconds);
    Q_INVOKABLE void seekTo(double seconds);
    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();
    Q_INVOKABLE void setVolume(double v);
    Q_INVOKABLE void toggleMute();
    Q_INVOKABLE void selectTrack(const QString &type, int id); // 0 turns the type off
    Q_INVOKABLE void cycle(const QString &property);
    Q_INVOKABLE void set(const QString &property, const QVariant &value);
    Q_INVOKABLE QVariant get(const QString &property) const;
    Q_INVOKABLE void command(const QStringList &args);
    Q_INVOKABLE QVariantList mediaDetails() const; // { label, detail }

    // Called by the renderer: mpv drops the video track if a file is loaded
    // before anything can draw it. Called again when the window is remade.
    void setRenderReady();
    // Tells mpv what it's drawing for: HDR10 up to `peak` nits, or ordinary SDR.
    void setHdrOutput(bool hdr, double peak);
    // Pauses while the TV changes mode, then carries on unless told otherwise.
    void hold(bool on);

signals:
    void activeChanged();
    void pausedChanged();
    void bufferingChanged();
    void positionChanged();
    void durationChanged();
    void volumeChanged();
    void speedChanged();
    void hdrVideoChanged();
    void tracksChanged();
    void chaptersChanged();
    void currentChanged();
    void frameReady();
    void finished();
    void failed(const QString &message);

private:
    void load();
    void remember();
    void drainEvents();
    void onProperty(const mpv_event_property *p);
    void onEnded(const mpv_event_end_file *e);
    void leave();

    std::shared_ptr<mpv_handle> m_mpv;
    History *m_history;
    QVector<MediaEntry> m_queue;
    int m_index = -1;
    bool m_active = false, m_loaded = false, m_paused = false, m_cachePause = false;
    bool m_muted = false, m_hasVideo = false, m_renderReady = false, m_resume = true;
    bool m_autoplayNext = true, m_subtitlesOff = false, m_hdrVideo = false, m_held = false;
    double m_position = 0, m_duration = 0, m_volume = 100, m_speed = 1, m_lastSaved = 0;
    qint64 m_entryId = -1;
    QVariantList m_tracks, m_chapters;
};
