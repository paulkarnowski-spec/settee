#include "app.h"
#include "browser.h"
#include "dlna.h"
#include "gamepad.h"
#include "history.h"
#include "mpvitem.h"
#include "player.h"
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
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QStandardPaths>
#include <clocale>
#include <cstdio>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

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
    // The scene graph has to share OpenGL with mpv's render API.
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
    QCoreApplication::setApplicationName("Settee");
    QCoreApplication::setApplicationVersion(SETTEE_VERSION);
    QGuiApplication qt(argc, argv);
    setlocale(LC_NUMERIC, "C"); // mpv insists; Qt resets it from the environment

#ifdef Q_OS_WIN
    if (AttachConsole(ATTACH_PARENT_PROCESS)) { // so --help is visible from a terminal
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

    QObject::connect(&pad, &Gamepad::key, &app, &App::sendKey);
    QObject::connect(&pad, &Gamepad::styleChanged, &app, &App::setPadStyle);
    QObject::connect(&player, &Player::activeChanged, &app, [&] { thumbs.setPaused(player.active()); });
    auto awake = [&] { app.keepAwake(player.active() && !player.paused()); };
    QObject::connect(&player, &Player::activeChanged, &app, awake);
    QObject::connect(&player, &Player::pausedChanged, &app, awake);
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
    ctx->setContextProperty("startFullscreen", !cli.isSet(windowed)
        && (cli.isSet(fullscreen) || Steam::inBigPicture() || app.setting("startFullscreen", true).toBool()));
    engine.load(QUrl("qrc:/qt/qml/Settee/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    app.setWindow(window);
    dlna.search();
    if (!targets.isEmpty())
        emit app.openRequested(targets);
    if (cli.isSet(automation))
        runAutomation(cli.value(automation), &app, window);

    const int rc = qt.exec();
    player.stop();
    return rc;
}
