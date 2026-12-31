#pragma once
#include <QCache>
#include <QImage>
#include <QMutex>
#include <QQuickImageProvider>
#include <QThread>
#include <QWaitCondition>

// Small pictures of the film at other times, for the seek bar. A second mpv holds the
// same file open and draws single frames into memory, so the film itself isn't disturbed.
// It's only started when somebody first touches the seek bar.
class SeekPreview : public QThread
{
    Q_OBJECT
    Q_PROPERTY(QString source READ source NOTIFY changed) // empty when there's nothing to show
    Q_PROPERTY(double aspect READ aspect NOTIFY changed)
public:
    explicit SeekPreview(QObject *parent = nullptr);
    ~SeekPreview() override;

    QString source() const { return m_shown ? QStringLiteral("image://preview/%1").arg(m_shown) : QString(); }
    double aspect() const { return m_aspect; }
    // The newest request wins; ones it overtakes are never fetched.
    Q_INVOKABLE void request(const QString &url, bool hdr, double seconds, double duration);
    Q_INVOKABLE void close(); // the film is over, or another is starting
    QImage latest() const;

signals:
    void changed();

protected:
    void run() override;

private:
    struct Session;
    struct Wanted
    {
        QString url;
        bool hdr = false;
        double seconds = -1; // none
        double step = 2;
        int tries = 0;
    };
    void deliver(const QString &url, const QImage &image);

    mutable QMutex m_mutex;
    QWaitCondition m_wake;
    Wanted m_wanted;
    bool m_quit = false;
    QImage m_latest;
    int m_shown = 0, m_serial = 0;
    double m_aspect = 16.0 / 9;
};

class PreviewProvider : public QQuickImageProvider
{
public:
    explicit PreviewProvider(SeekPreview *p) : QQuickImageProvider(Image), m_preview(p) {}
    QImage requestImage(const QString &, QSize *size, const QSize &) override
    {
        const QImage i = m_preview->latest();
        if (size)
            *size = i.size();
        return i;
    }
private:
    SeekPreview *m_preview;
};
