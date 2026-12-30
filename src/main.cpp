#include "app.h"
#include "browser.h"
#include "dlna.h"
#include "gamepad.h"
#include "hdr.h"
#include "history.h"
#include "player.h"
#include "rtx.h"
#include "steam.h"
#include "thumbnails.h"

#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QIcon>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMetaEnum>
#include <QMouseEvent>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QStandardPaths>
#include <clocale>
#include <cstdio>
#ifdef Q_OS_WIN
#include <windows.h>
#include <QAbstractNativeEventFilter>
#include <rhi/qrhi.h>
#endif

// Pretends the screen can do HDR and starts with it off, so that everything
// except the screen can be tested anywhere. The colours look wrong: they're
// HDR10 values shown as if they were ordinary ones.
struct SimulatedHdr : Hdr::Backend
{
    bool on = false;
    Hdr::Screen query(QWindow *) override { return {true, on, 800}; }
    bool enable(QWindow *, bool v) override { on = v; return true; }
    void restore() override { on = false; }
};

#ifdef Q_OS_WIN
// Someone turned HDR on or off, or plugged in another screen.
class DisplayWatcher : public QAbstractNativeEventFilter
{
public:
    explicit DisplayWatcher(Hdr *h) : m_hdr(h)
    {
        m_later.setSingleShot(true);
        m_later.setInterval(500);
        QObject::connect(&m_later, &QTimer::timeout, h, &Hdr::refresh);
    }
    bool nativeEventFilter(const QByteArray &, void *message, qintptr *) override
    {
        const UINT m = static_cast<MSG *>(message)->message;
        if (m == WM_DISPLAYCHANGE || m == WM_EXITSIZEMOVE)
            m_later.start();
        return false;
    }
private:
    Hdr *m_hdr;
    QTimer m_later;
};
#endif

// HDR is decided when a window's surface is made, so changing it takes a new one.
static void remakeWindow(QQuickWindow *w, bool hdr)
{
    w->setProperty("_qt_sg_hdr_format", hdr ? QByteArray("hdr10") : QByteArray());
    if (!w->handle())
        return;
    const auto visibility = w->visibility();
    const QRect geometry = w->geometry();
    const bool quits = QGuiApplication::quitOnLastWindowClosed();
    QGuiApplication::setQuitOnLastWindowClosed(false);
    w->destroy();
    if (visibility == QWindow::Windowed)
        w->setGeometry(geometry);
    w->setVisibility(visibility);
    w->requestActivate();
    QTimer::singleShot(0, w, [quits] { QGuiApplication::setQuitOnLastWindowClosed(quits); });
}

// "Down;Select;wait:500;shot:/tmp/a.png;quit" - drives the interface the way a
// controller would. Used by CI to check that a build really starts and draws.
static void runAutomation(QString script, App *app, QQuickWindow *window)
{
    auto *steps = new QStringList(script.split(';', Qt::SkipEmptyParts));
    auto *timer = new QTimer(app);
    timer->setSingleShot(true);
    QObject::connect(timer, &QTimer::timeout, app, [=] {
        if (steps->isEmpty())
            return;
        const QString s = steps->takeFirst().trimmed();
        int delay = 120;
        if (s.startsWith("wait:")) {
            delay = s.mid(5).toInt();
        } else if (s.startsWith("shot:")) {
            const QString f = s.mid(5);
            const bool ok = window->grabWindow().save(f);
            fprintf(stderr, "%s %s\n", ok ? "saved" : "FAILED to save", qPrintable(f));
        } else if (s.startsWith("move:") || s.startsWith("wheel:") || s == "click") {
            // "move:0.5,0.9" as fractions of the window; "wheel:-3" in notches, down.
            // "click" is at the last place moved to.
            static QPointF at;
            if (s[0] == 'm') {
                const QStringList xy = s.mid(5).split(',');
                at = QPointF(xy.value(0).toDouble() * window->width(), xy.value(1).toDouble() * window->height());
                QMouseEvent e(QEvent::MouseMove, at, window->mapToGlobal(at), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
                QCoreApplication::sendEvent(window, &e);
            } else if (s[0] == 'c') {
                for (const auto t : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
                    QMouseEvent e(t, at, window->mapToGlobal(at), Qt::LeftButton,
                                  t == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
                    QCoreApplication::sendEvent(window, &e);
                }
            } else {
                QWheelEvent e(at, window->mapToGlobal(at), {}, {0, int(120 * s.mid(6).toDouble())}, Qt::NoButton,
                              Qt::NoModifier, Qt::NoScrollPhase, false);
                QCoreApplication::sendEvent(window, &e);
            }
        } else if (s == "quit") {
            QCoreApplication::quit();
            return;
        } else {
            const int k = QMetaEnum::fromType<Qt::Key>().keyToValue(qPrintable("Key_" + s));
            if (k < 0) {
                fprintf(stderr, "unknown key %s\n", qPrintable(s));
            } else {
                app->sendKey(k, true, false);
                app->sendKey(k, false, false);
            }
        }
        timer->start(delay);
    });
    timer->start(1500);
}

int main(int argc, char *argv[])
{
    // The scene graph has to share a graphics API with mpv's renderer.
#ifdef Q_OS_WIN
    QQuickWindow::setGraphicsApi(QSGRendererInterface::Direct3D11);
#else
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
#endif
    QCoreApplication::setApplicationName("Settee");
    QCoreApplication::setApplicationVersion(SETTEE_VERSION);
    QGuiApplication qt(argc, argv);
    setlocale(LC_NUMERIC, "C"); // mpv insists; Qt resets it from the environment

#ifdef Q_OS_WIN
    // So that --help is visible from a terminal, unless the output already goes somewhere.
    if (!GetStdHandle(STD_ERROR_HANDLE) && AttachConsole(ATTACH_PARENT_PROCESS)) {
        freopen("CONOUT$", "w", stdout);
        freopen("CONOUT$", "w", stderr);
    }
#endif

    QCommandLineParser cli;
    cli.setApplicationDescription("A media player for the sofa.");
    cli.addHelpOption();
    cli.addVersionOption();
    const QCommandLineOption fullscreen("fullscreen", "Start full screen."), windowed("windowed", "Start in a window."),
        steam("add-to-steam", "Add Settee to the Steam library, then exit. Steam must be closed."),
        profile("profile", "Keep settings and history in <folder>.", "folder"),
        automation("automation", "Run scripted input (for testing).", "script");
    QCommandLineOption hidden = automation;
    hidden.setFlags(QCommandLineOption::HiddenFromHelp);
    cli.addOptions({fullscreen, windowed, steam, profile, hidden});
    cli.addPositionalArgument("media", "Files or addresses to play.", "[media...]");
    cli.process(qt);

    if (cli.isSet(steam)) {
        const auto r = Steam::addToLibrary(QCoreApplication::applicationFilePath());
        printf("%s\n", qPrintable(Steam::message(r)));
        return r == Steam::Result::Added || r == Steam::Result::AlreadyThere ? 0 : 1;
    }

    QStringList targets;
    for (const QString &a : cli.positionalArguments())
        targets << (QFileInfo::exists(a) ? QFileInfo(a).absoluteFilePath() : a);

    // Opening another file from Explorer goes to the player that's already up.
    const bool isolated = cli.isSet(profile) || cli.isSet(automation);
    const QString serverName = "settee-" + QString::fromLocal8Bit(qgetenv(
#ifdef Q_OS_WIN
        "USERNAME"
#else
        "USER"
#endif
    ));
    QLocalServer server;
    if (!isolated) {
        QLocalSocket s;
        s.connectToServer(serverName);
        if (s.waitForConnected(300)) {
            s.write(targets.join('\n').toUtf8() + '\n');
            s.waitForBytesWritten(1000);
            s.disconnectFromServer();
            return 0;
        }
        QLocalServer::removeServer(serverName);
        server.setSocketOptions(QLocalServer::UserAccessOption);
        server.listen(serverName);
    }

    for (const char *f : {"Figtree_400Regular", "Figtree_500Medium", "Figtree_600SemiBold", "Figtree_700Bold", "lucide"})
        if (QFontDatabase::addApplicationFont(QString(":/qt/qml/Settee/assets/fonts/%1.ttf").arg(f)) < 0)
            qWarning("Font missing: %s", f);
    QGuiApplication::setFont(QFont("Figtree"));
    QGuiApplication::setWindowIcon(QIcon(":/qt/qml/Settee/assets/icon.png"));

    const QString configDir = cli.isSet(profile) ? QDir(cli.value(profile)).absolutePath()
        : QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    const QString cacheDir = cli.isSet(profile) ? configDir + "/cache"
        : QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    QDir().mkpath(configDir);

    // Declared so that the window and engine go first and the mpv core last.
    History history(configDir + "/history.json");
    Player player(&history, configDir);
    Thumbnails thumbs(cacheDir + "/thumbnails");
    App app(configDir, Steam::inBigPicture());
    Dlna dlna;
    Browser browser(&dlna, &history);
    Gamepad pad;
    const bool simulateHdr = qEnvironmentVariableIsSet("SETTEE_SIMULATE_HDR");
    Hdr hdr(simulateHdr ? std::make_unique<SimulatedHdr>() : Hdr::systemBackend());

    QObject::connect(&pad, &Gamepad::key, &app, &App::sendKey);
    QObject::connect(&pad, &Gamepad::styleChanged, &app, &App::setPadStyle);
    QObject::connect(&player, &Player::activeChanged, &app, [&] { thumbs.setPaused(player.active()); });
    auto awake = [&] { app.keepAwake(player.active() && !player.paused()); };
    QObject::connect(&player, &Player::activeChanged, &app, awake);
    QObject::connect(&player, &Player::pausedChanged, &app, awake);
    auto playback = [&] { hdr.setPlayback(player.active(), player.wantsHdrScreen()); };
    QObject::connect(&player, &Player::activeChanged, &hdr, playback);
    QObject::connect(&player, &Player::hdrVideoChanged, &hdr, playback);
    QObject::connect(&player, &Player::rtxChanged, &hdr, playback);
    QObject::connect(&hdr, &Hdr::switching, &player, &Player::hold);
    auto describe = [&] { hdr.setFilmInfo(player.hdrInfo()); };
    QObject::connect(&player, &Player::pictureSettled, &hdr, describe);
    QObject::connect(&player, &Player::activeChanged, &hdr, describe);
    QObject::connect(&hdr, &Hdr::changed, &player, [&] { player.setHdrOutput(hdr.output(), hdr.targetPeak()); });
    QObject::connect(&server, &QLocalServer::newConnection, &app, [&] {
        while (QLocalSocket *s = server.nextPendingConnection()) {
            QObject::connect(s, &QLocalSocket::disconnected, s, [s, &app] {
                emit app.openRequested(QString::fromUtf8(s->readAll()).split('\n', Qt::SkipEmptyParts));
                s->deleteLater();
            });
        }
    });

    QQmlApplicationEngine engine;
    engine.addImportPath("qrc:/qt/qml");
    engine.addImageProvider("thumb", new ThumbProvider(&thumbs));
    auto *ctx = engine.rootContext();
    ctx->setContextProperty("app", &app);
    ctx->setContextProperty("core", &player);
    ctx->setContextProperty("files", &browser);
    ctx->setContextProperty("dlna", &dlna);
    ctx->setContextProperty("history", &history);
    ctx->setContextProperty("hdr", &hdr);
    ctx->setContextProperty("startFullscreen", !cli.isSet(windowed)
        && (cli.isSet(fullscreen) || Steam::inBigPicture() || app.setting("startFullscreen", true).toBool()));
    engine.load(QUrl("qrc:/qt/qml/Settee/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    app.setWindow(window);
    QObject::connect(&hdr, &Hdr::surfaceOutdated, window, [&, window] {
        remakeWindow(window, hdr.wantsSurface());
        if (simulateHdr)
            hdr.setOutput(hdr.wantsSurface());
    });
    QObject::connect(window, &QWindow::visibilityChanged, &hdr, [&](QWindow::Visibility v) {
        if (v != QWindow::Hidden) // which it is for a moment while being remade
            hdr.setFullscreen(v == QWindow::FullScreen);
    });
    QObject::connect(window, &QWindow::screenChanged, &hdr, &Hdr::refresh, Qt::QueuedConnection);
    auto sized = [&player, window] { player.setScreenSize(window->size() * window->effectiveDevicePixelRatio()); };
    QObject::connect(window, &QWindow::widthChanged, &player, sized);
    QObject::connect(window, &QWindow::heightChanged, &player, sized);
    QObject::connect(window, &QWindow::screenChanged, &player, sized, Qt::QueuedConnection);
    sized();
    if (qEnvironmentVariableIsSet("SETTEE_SIMULATE_RTX"))
        player.setRtxOffered(true); // whatever the card; shows that a refusal does no harm
#ifdef Q_OS_WIN
    // Ask which card Qt really draws with: a laptop may have two.
    QObject::connect(window, &QQuickWindow::beforeRendering, &player, [&player, window, asked = false]() mutable {
        if (asked || !window->rhi())
            return;
        asked = true;
        const QString card = QString::fromUtf8(window->rhi()->driverInfo().deviceName);
        qInfo("drawing with %s", qPrintable(card));
        if (Rtx::capable(card))
            QMetaObject::invokeMethod(&player, [&player] { player.setRtxOffered(true); }, Qt::QueuedConnection);
    }, Qt::DirectConnection);
    // The GUI thread waits during synchronising, so its objects can be read here.
    QObject::connect(window, &QQuickWindow::beforeSynchronizing, &hdr,
        [&hdr, window, simulateHdr, chain = (void *)nullptr, size = QSize(), sent = HdrInfo()]() mutable {
            QRhiSwapChain *s = window->swapChain();
            if (!s || (s->format() != QRhiSwapChain::HDR10 && !simulateHdr))
                return;
            const HdrInfo now = hdr.info();
            const bool fresh = s != chain || s->currentPixelSize() != size; // starts out with none
            if (fresh ? !now.valid && !sent.valid : now == sent)
                return;
            chain = s;
            size = s->currentPixelSize();
            sent = now;
            const QString error = sendHdrInfo(window, now);
            qInfo("HDR details: %s, up to %g nits, brightest %g, average %g: %s", now.valid ? "sent" : "cleared",
                  now.maxLuma, now.maxCll, now.maxFall, error.isEmpty() ? "ok" : qPrintable(error));
            QMetaObject::invokeMethod(&hdr, [&hdr, error] { hdr.setInfoResult(error); }, Qt::QueuedConnection);
        }, Qt::DirectConnection);
    QObject::connect(&hdr, &Hdr::changed, window, &QQuickWindow::update);
    DisplayWatcher watcher(&hdr);
    qt.installNativeEventFilter(&watcher);
    if (!simulateHdr) {
        // Believe the surface, not the request: Qt falls back to SDR by itself.
        QObject::connect(window, &QQuickWindow::beforeSynchronizing, &hdr, [&hdr, window, last = false]() mutable {
            const auto *s = window->swapChain();
            const bool now = s && s->format() == QRhiSwapChain::HDR10;
            if (now != last) {
                last = now;
                QMetaObject::invokeMethod(&hdr, [&hdr, now] { hdr.setOutput(now); }, Qt::QueuedConnection);
            }
        }, Qt::DirectConnection);
    }
#endif
    hdr.setFullscreen(window->visibility() == QWindow::FullScreen);
    hdr.setWindow(window);
    dlna.search();
    if (!targets.isEmpty())
        emit app.openRequested(targets);
    if (cli.isSet(automation))
        runAutomation(cli.value(automation), &app, window);

    const int rc = qt.exec();
    player.stop();
    hdr.restore();
    return rc;
}
