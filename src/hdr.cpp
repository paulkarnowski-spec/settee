#include "hdr.h"

namespace {
constexpr int kPollMs = 250, kMaxPolls = 24; // some TVs take several seconds
constexpr int kSettleMs = 1500;              // picture back before the film goes on
constexpr int kGiveBackMs = 2500;            // choosing another film shouldn't flash twice
}

Hdr::Hdr(std::unique_ptr<Backend> backend, QObject *parent) : QObject(parent), m_backend(std::move(backend))
{
    m_poll.setInterval(kPollMs);
    connect(&m_poll, &QTimer::timeout, this, &Hdr::poll);
    m_settle.setSingleShot(true);
    m_settle.setInterval(kSettleMs);
    connect(&m_settle, &QTimer::timeout, this, &Hdr::endSwitch);
    m_giveBack.setSingleShot(true);
    m_giveBack.setInterval(kGiveBackMs);
    connect(&m_giveBack, &QTimer::timeout, this, &Hdr::restore);
}

Hdr::~Hdr() { restore(); }

double Hdr::targetPeak() const
{
    if (m_peak > 0)
        return qBound(100.0, m_peak, 10000.0);
    // Screens that don't say, or say something absurd, get a typical HDR TV.
    return m_screen.peak >= 250 ? qMin(m_screen.peak, 10000.0) : 1000.0;
}

QString Hdr::explanation() const
{
    if (m_output)
        return tr("The screen is being sent HDR10, 10 bits per colour. Highlights are fitted to %1 nits.").arg(qRound(targetPeak()));
    QString why;
    if (!m_backend)
        why = tr("HDR output isn't available on this system.");
    else if (m_mode == "off")
        why = tr("HDR is off in Settee's settings.");
    else if (m_busy)
        why = tr("The screen is changing to HDR.");
    else if (m_screen.enabled)
        why = tr("Windows has HDR on, but gave Settee an ordinary window.");
    else if (!m_screen.supported)
        why = tr("Windows says this screen doesn't support HDR.");
    else if (m_refused)
        why = tr("Windows couldn't turn HDR on for this screen.");
    else if (m_mode == "follow")
        why = tr("HDR is off in Windows, and Settee is set to do the same.");
    else if (!m_fullscreen)
        why = tr("Settee only turns HDR on in full screen.");
    return tr("Converted for an ordinary screen.") + (why.isEmpty() ? QString() : ' ' + why);
}

QString Hdr::screenInfo() const
{
    QString s = m_screen.enabled ? tr("HDR is on in Windows.")
        : m_screen.supported ? tr("Supports HDR, which is off in Windows.") : tr("No HDR support reported.");
    if (m_screen.peak > 0)
        s += ' ' + tr("Reports a peak brightness of %1 nits.").arg(qRound(m_screen.peak));
    return s;
}

HdrInfo Hdr::info() const
{
    return m_tellScreen && m_output && m_film.valid ? m_film.limitedTo(targetPeak()) : HdrInfo();
}

QString Hdr::told() const
{
    const HdrInfo i = info();
    if (!i.valid)
        return m_tellScreen ? tr("Nothing: no HDR picture is being shown.") : tr("Nothing. HDR details are off in Settings.");
    if (!m_infoError.isEmpty())
        return tr("Windows wouldn't take the film's HDR details (%1).").arg(m_infoError);
    QString s = tr("Made for screens up to %1 nits").arg(qRound(i.maxLuma));
    if (i.maxCll > 0)
        s += tr(", brightest point %1").arg(qRound(i.maxCll));
    if (i.maxFall > 0)
        s += tr(", brightest scene %1 on average").arg(qRound(i.maxFall));
    return s + tr(". Windows accepted this, but may not pass it on.");
}

void Hdr::setTellScreen(bool on)
{
    if (on == m_tellScreen)
        return;
    m_tellScreen = on;
    emit changed();
}

void Hdr::setFilmInfo(const HdrInfo &film)
{
    if (film == m_film)
        return;
    m_film = film;
    emit changed();
}

void Hdr::setInfoResult(const QString &error)
{
    if (error == m_infoError)
        return;
    m_infoError = error;
    emit changed();
}

void Hdr::setMode(const QString &m)
{
    if (m == m_mode)
        return;
    m_mode = m;
    m_refused = false;
    emit changed();
    refresh();
}

void Hdr::setPeak(double nits)
{
    if (nits == m_peak)
        return;
    m_peak = nits;
    emit changed();
}

void Hdr::setWindow(QWindow *w)
{
    m_window = w;
    refresh();
}

void Hdr::setFullscreen(bool f)
{
    if (f == m_fullscreen)
        return;
    m_fullscreen = f;
    emit changed();
    evaluate();
}

void Hdr::setPlayback(bool active, bool hdrVideo)
{
    if (active != m_active)
        m_refused = false;
    m_active = active;
    m_hdrVideo = hdrVideo;
    evaluate();
}

void Hdr::setOutput(bool hdr)
{
    if (hdr == m_output)
        return;
    m_output = hdr;
    emit changed();
}

void Hdr::refresh()
{
    if (!m_backend)
        return;
    const Screen now = m_backend->query(m_window);
    const bool different = now != m_screen;
    m_screen = now;
    if (different)
        emit changed();

    const bool wants = m_mode != "off" && m_screen.enabled;
    if (wants != m_wantsSurface) {
        m_wantsSurface = wants;
        emit surfaceOutdated();
    }
    evaluate();
}

void Hdr::evaluate()
{
    if (!m_backend)
        return;
    if (m_switched) {
        if (m_mode != "auto")
            restore();
        else if (m_active)
            m_giveBack.stop();
        else if (!m_giveBack.isActive())
            m_giveBack.start();
        return;
    }
    if (m_mode == "auto" && m_active && m_hdrVideo && m_fullscreen && m_screen.supported && !m_screen.enabled && !m_refused)
        beginSwitch();
}

void Hdr::beginSwitch()
{
    m_busy = true;
    emit changed();
    emit switching(true);
    if (!m_backend->enable(m_window, true)) {
        m_refused = true;
        endSwitch();
        return;
    }
    m_switched = true;
    m_polls = 0;
    m_poll.start();
}

void Hdr::poll()
{
    refresh();
    if (!m_poll.isActive()) // refresh() can lead back here through restore()
        return;
    if (m_screen.enabled) {
        m_poll.stop();
        m_settle.start();
    } else if (++m_polls >= kMaxPolls) {
        m_refused = true;
        restore();
    }
}

void Hdr::endSwitch()
{
    if (!m_busy)
        return;
    m_busy = false;
    emit changed();
    emit switching(false);
}

void Hdr::restore()
{
    m_giveBack.stop();
    if (!m_switched)
        return;
    m_switched = false;
    m_poll.stop();
    m_settle.stop();
    m_backend->restore();
    endSwitch();
    // The screen reports its new state a little later; see refresh() callers.
    QTimer::singleShot(kPollMs, this, &Hdr::refresh);
    QTimer::singleShot(kSettleMs, this, &Hdr::refresh);
}

#ifndef Q_OS_WIN
std::unique_ptr<Hdr::Backend> Hdr::systemBackend() { return nullptr; }
#endif
