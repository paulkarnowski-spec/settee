#pragma once
#include "hdrinfo.h"
#include <QObject>
#include <QTimer>
#include <memory>

class QWindow;

// Decides when the picture goes out in HDR.
//
// The window can only be HDR while Windows itself has HDR on for that screen,
// and has to be remade when that changes. So for an HDR film this turns the
// screen's HDR mode on, asks for a new window, and puts things back afterwards.
class Hdr : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool output READ output NOTIFY changed)       // what's on screen now is HDR10
    Q_PROPERTY(bool supported READ supported NOTIFY changed) // this screen can do HDR
    Q_PROPERTY(bool offered READ offered CONSTANT)           // this platform can do HDR
    Q_PROPERTY(QString explanation READ explanation NOTIFY changed) // what an HDR video looks like now, and why
    Q_PROPERTY(QString screenInfo READ screenInfo NOTIFY changed)
    Q_PROPERTY(bool tellScreen READ tellScreen WRITE setTellScreen NOTIFY changed) // pass on the film's HDR10 metadata
    Q_PROPERTY(QString told READ told NOTIFY changed)
    Q_PROPERTY(QString mode READ mode WRITE setMode NOTIFY changed) // auto, follow, off
    Q_PROPERTY(double peak READ peak WRITE setPeak NOTIFY changed)  // nits; 0 asks the screen
public:
    struct Screen
    {
        bool supported = false, enabled = false;
        double peak = 0; // nits, 0 when unknown
        bool operator==(const Screen &) const = default;
    };
    // The part that touches the operating system.
    struct Backend
    {
        virtual ~Backend() = default;
        virtual Screen query(QWindow *w) = 0;
        virtual bool enable(QWindow *w, bool on) = 0;
        // Turns off what enable() turned on, even if the window has moved to another screen.
        virtual void restore() = 0;
    };
    static std::unique_ptr<Backend> systemBackend(); // null where there's no HDR support

    explicit Hdr(std::unique_ptr<Backend> backend, QObject *parent = nullptr);
    ~Hdr() override;

    bool output() const { return m_output; }
    bool supported() const { return m_screen.supported; }
    bool offered() const { return m_backend != nullptr; }
    QString mode() const { return m_mode; }
    double peak() const { return m_peak; }
    QString explanation() const;
    QString screenInfo() const;
    double targetPeak() const; // what mpv should aim for
    bool wantsSurface() const { return m_wantsSurface; }

    bool tellScreen() const { return m_tellScreen; }
    QString told() const;
    HdrInfo info() const;             // what the window should carry now
    void setTellScreen(bool on);
    void setFilmInfo(const HdrInfo &film); // invalid when nothing HDR is playing
    void setInfoResult(const QString &error);

    void setMode(const QString &m);
    void setPeak(double nits);
    void setWindow(QWindow *w);
    void setFullscreen(bool f);
    void setPlayback(bool active, bool hdrVideo);
    void setOutput(bool hdr); // reported by whoever made the window's surface
    void refresh();           // the screens may have changed
    void restore();           // undo our change now

signals:
    void changed();
    void surfaceOutdated();    // the window must be remade to match wantsSurface()
    void switching(bool busy); // the TV goes black for a moment; hold the film

private:
    void evaluate();
    void beginSwitch();
    void endSwitch();
    void poll();

    std::unique_ptr<Backend> m_backend;
    QWindow *m_window = nullptr;
    Screen m_screen;
    QString m_mode = "auto";
    double m_peak = 0;
    bool m_tellScreen = false;
    HdrInfo m_film;
    QString m_infoError;
    bool m_output = false, m_wantsSurface = false, m_fullscreen = false;
    bool m_active = false, m_hdrVideo = false;
    bool m_switched = false; // we turned HDR on, so we turn it off
    bool m_refused = false;  // it didn't work; don't keep trying during this film
    bool m_busy = false;
    int m_polls = 0;
    QTimer m_poll, m_settle, m_giveBack;
};
