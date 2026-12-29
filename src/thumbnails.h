#pragma once
#include <QMutex>
#include <QQuickAsyncImageProvider>
#include <QThread>
#include <QWaitCondition>
#include <atomic>

class ThumbResponse;

// image://thumb/<path>: local artwork if there is any, otherwise a frame that
// mpv pulls from the file. One worker, newest request first, cached on disk.
class Thumbnails : public QThread
{
public:
    explicit Thumbnails(const QString &cacheDir);
    ~Thumbnails() override;
    void enqueue(ThumbResponse *r);
    void drop(ThumbResponse *r);
    void setPaused(bool p); // don't compete with playback for the decoder

protected:
    void run() override;

private:
    QImage make(const QString &path);
    bool extract(const QString &path, const QString &target, bool hdr = false);

    QString m_cache;
    QMutex m_mutex;
    QWaitCondition m_wake;
    QList<ThumbResponse *> m_queue;
    ThumbResponse *m_working = nullptr;
    bool m_paused = false;
    std::atomic<bool> m_quit{false};
};

class ThumbProvider : public QQuickAsyncImageProvider
{
public:
    explicit ThumbProvider(Thumbnails *t) : m_thumbs(t) {}
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &size) override;
private:
    Thumbnails *m_thumbs;
};
