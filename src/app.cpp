#include "app.h"
#include "steam.h"
#include <QCoreApplication>
#include <QDir>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QThreadPool>
#include <QUrl>
#include <QWindow>
#ifdef Q_OS_WIN
#include <windows.h>
#include <wincred.h>
#include <powrprof.h>
#endif

App::App(const QString &configDir, bool bigPicture, QObject *parent)
    : QObject(parent), m_settings(configDir + "/settings.ini", QSettings::IniFormat), m_bigPicture(bigPicture)
{
    m_inputMode = bigPicture ? "pad" : "keys";
    m_cursorTimer.setSingleShot(true);
    m_cursorTimer.setInterval(2500);
    connect(&m_cursorTimer, &QTimer::timeout, this, [this] {
        m_cursorHidden = true;
        updateCursor();
    });
    refreshPlaces();
}

void App::refreshPlaces()
{
    // Asking about a drive can block for seconds when it's a dead network mapping.
    QThreadPool::globalInstance()->start([self = QPointer<App>(this), app = QCoreApplication::instance()] {
        QVariantList out;
        auto add = [&](const QString &title, const QString &icon, const QString &path, const QString &detail = {}) {
            for (const auto &v : std::as_const(out))
                if (v.toMap()["uri"] == path)
                    return;
            out << QVariantMap{{"title", title}, {"icon", icon}, {"uri", path}, {"detail", detail}};
        };
        auto lib = [&](QStandardPaths::StandardLocation l, const QString &title, const QString &icon) {
            const QString p = QStandardPaths::writableLocation(l);
            if (QDir(p).exists() && QDir(p) != QDir::home())
                add(title, icon, p);
        };
        lib(QStandardPaths::MoviesLocation, tr("Videos"), "film");
        lib(QStandardPaths::MusicLocation, tr("Music"), "music");
        lib(QStandardPaths::PicturesLocation, tr("Pictures"), "image");
        lib(QStandardPaths::DownloadLocation, tr("Downloads"), "download");
#ifdef Q_OS_WIN
        for (const QFileInfo &d : QDir::drives()) {
            const QString root = d.absoluteFilePath();
            const UINT type = GetDriveTypeW(reinterpret_cast<const wchar_t *>(
                QDir::toNativeSeparators(root).utf16()));
            if (type == DRIVE_NO_ROOT_DIR)
                continue;
            const QString letter = root.left(2);
            const QStorageInfo info(root);
            const QString label = info.isReady() ? info.name() : QString();
            if (type != DRIVE_FIXED && !info.isReady())
                continue;
            const QString icon = type == DRIVE_REMOTE ? "server" : type == DRIVE_REMOVABLE ? "usb" : "hard-drive";
            add(label.isEmpty() ? tr("Drive %1").arg(letter) : label, icon, root, letter);
        }
#else
        add(tr("Home folder"), "house", QDir::homePath());
        for (const QStorageInfo &s : QStorageInfo::mountedVolumes()) {
            const QString r = s.rootPath();
            const QString fs = s.fileSystemType();
            const bool net = fs.startsWith("nfs") || fs.startsWith("cifs") || fs.startsWith("smb");
            if (s.isValid() && s.isReady() && (net || r.startsWith("/media/") || r.startsWith("/run/media/") || r.startsWith("/mnt/")))
                add(s.displayName().section('/', -1), net ? "server" : "usb", r);
        }
        add(tr("File system"), "hard-drive", "/");
#endif
        QMetaObject::invokeMethod(app, [self, out] {
            if (self && self->m_places != out) {
                self->m_places = out;
                emit self->placesChanged();
            }
        }, Qt::QueuedConnection);
    });
}

QVariantList App::shares() const { return m_settings.value("shares").toList(); }

QString App::normaliseShare(const QString &address, QString *error)
{
    QString a = address.trimmed();
    a.replace('\\', '/');
#ifdef Q_OS_WIN
    static const QRegularExpression scheme("^(smb:)?/*", QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression drive("^[A-Za-z]:(/|$)");
    if (!drive.match(a).hasMatch())
        a = "//" + a.remove(scheme);
    while (a.size() > 3 && a.endsWith('/'))
        a.chop(1);
    if (a.size() <= 2 || a.contains("..") || a.contains(QRegularExpression("[<>\"|?*]"))) {
        *error = tr("That doesn't look like a network address. Try something like nas/films.");
        return {};
    }
#else
    if (!a.startsWith('/') || a.startsWith("//")) {
        *error = tr("On Linux, mount the share first, then enter the folder it's mounted at.");
        return {};
    }
#endif
    return a;
}

void App::addShare(const QString &address, const QString &user, const QString &password)
{
    QString error;
    const QString path = normaliseShare(address, &error);
    if (path.isEmpty()) {
        emit shareChecked(false, error);
        return;
    }
#ifdef Q_OS_WIN
    if (!user.isEmpty() && path.startsWith("//")) {
        // Goes to Windows Credential Manager, like Explorer's "remember my
        // credentials". Settee never stores passwords itself.
        const std::wstring target = path.section('/', 2, 2).toStdWString();
        const std::wstring name = user.toStdWString(), secret = password.toStdWString();
        CREDENTIALW c{};
        c.Type = CRED_TYPE_DOMAIN_PASSWORD;
        c.TargetName = const_cast<wchar_t *>(target.c_str());
        c.UserName = const_cast<wchar_t *>(name.c_str());
        c.CredentialBlob = reinterpret_cast<LPBYTE>(const_cast<wchar_t *>(secret.c_str()));
        c.CredentialBlobSize = DWORD(secret.size() * sizeof(wchar_t));
        c.Persist = CRED_PERSIST_LOCAL_MACHINE;
        if (!CredWriteW(&c, 0)) {
            emit shareChecked(false, tr("Windows wouldn't save that user name and password."));
            return;
        }
    }
#else
    Q_UNUSED(user) Q_UNUSED(password)
#endif
    QThreadPool::globalInstance()->start([self = QPointer<App>(this), path, app = QCoreApplication::instance()] {
        // A bare server name has no folder to test; opening it lists its shares.
        const bool ok = (path.startsWith("//") && path.count('/') == 2) || QDir(path).exists();
        QMetaObject::invokeMethod(app, [self, path, ok] {
            if (!self)
                return;
            if (!ok) {
                emit self->shareChecked(false, tr("Can't open %1. Check the name, and whether it needs a password.")
                                                   .arg(QDir::toNativeSeparators(path)));
                return;
            }
            QVariantList l = self->shares();
            bool known = false;
            for (const auto &v : std::as_const(l))
                known |= v.toMap()["uri"].toString().compare(path, Qt::CaseInsensitive) == 0;
            if (!known) {
                const QString leaf = path.section('/', -1);
                l << QVariantMap{{"title", leaf}, {"uri", path}, {"icon", "server"},
                                 {"detail", QDir::toNativeSeparators(path)}};
                self->m_settings.setValue("shares", l);
                emit self->sharesChanged();
            }
            emit self->shareChecked(true, path);
        }, Qt::QueuedConnection);
    });
}

void App::removeShare(const QString &uri)
{
    QVariantList l = shares();
    l.removeIf([&](const QVariant &v) { return v.toMap()["uri"].toString() == uri; });
    m_settings.setValue("shares", l);
    emit sharesChanged();
}

QVariantList App::favourites() const { return m_settings.value("favourites").toList(); }

bool App::isFavourite(const QString &uri) const
{
    const auto l = favourites();
    return std::any_of(l.begin(), l.end(), [&](const QVariant &v) { return v.toMap()["uri"].toString() == uri; });
}

void App::addFavourite(const QVariantMap &place)
{
    const QString uri = place["uri"].toString();
    if (uri.isEmpty() || isFavourite(uri))
        return;
    QVariantMap kept;
    for (const char *k : {"uri", "title", "detail", "icon"})
        kept[k] = place[k].toString();
    m_settings.setValue("favourites", favourites() << kept);
    emit favouritesChanged();
}

void App::removeFavourite(const QString &uri)
{
    QVariantList l = favourites();
    if (!l.removeIf([&](const QVariant &v) { return v.toMap()["uri"].toString() == uri; }))
        return;
    m_settings.setValue("favourites", l);
    emit favouritesChanged();
}

QVariant App::setting(const QString &key, const QVariant &fallback) const
{
    const QVariant v = m_settings.value("ui/" + key, fallback);
    // INI files store everything as text; hand back the type the caller expects.
    if (fallback.typeId() == QMetaType::Bool)
        return v.toBool();
    if (fallback.typeId() == QMetaType::Int || fallback.typeId() == QMetaType::Double)
        return v.toDouble();
    return v;
}

void App::setSetting(const QString &key, const QVariant &value)
{
    m_settings.setValue("ui/" + key, value);
    ++m_revision;
    emit settingsChanged();
}

static bool simulatePower() { return qEnvironmentVariableIsSet("SETTEE_SIMULATE_POWER"); }

#ifdef Q_OS_WIN
// Everyone has this right by default, but a program has to switch it on.
static bool allowPowerChanges()
{
    HANDLE token;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token))
        return false;
    TOKEN_PRIVILEGES p{};
    p.PrivilegeCount = 1;
    p.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    const bool ok = LookupPrivilegeValueW(nullptr, L"SeShutdownPrivilege", &p.Privileges[0].Luid)
        && AdjustTokenPrivileges(token, FALSE, &p, 0, nullptr, nullptr)
        && GetLastError() == ERROR_SUCCESS; // it "succeeds" even when it did nothing
    CloseHandle(token);
    return ok;
}
#endif

bool App::canSleep() const
{
    if (simulatePower())
        return true;
#ifdef Q_OS_WIN
    return IsPwrSuspendAllowed();
#else
    return canShutDown();
#endif
}

bool App::canShutDown() const
{
#ifdef Q_OS_WIN
    return true;
#else
    return simulatePower() || !QStandardPaths::findExecutable("systemctl").isEmpty();
#endif
}

void App::sleepComputer()
{
    // The call returns only once the computer has woken, so let the menu close first.
    QTimer::singleShot(300, this, [this] {
        bool ok = true;
#ifdef Q_OS_WIN
        ok = allowPowerChanges();
        if (simulatePower())
            qInfo("simulated sleep: right %d, supported %d", ok, int(IsPwrSuspendAllowed()));
        else
            ok = ok && SetSuspendState(FALSE, FALSE, FALSE);
#else
        if (simulatePower())
            qInfo("simulated sleep");
        else
            ok = QProcess::startDetached("systemctl", {"suspend"});
#endif
        if (!ok)
            emit powerFailed(tr("The computer wouldn't go to sleep."));
    });
}

void App::shutDownComputer()
{
    QTimer::singleShot(300, this, [this] {
        bool ok = true;
#ifdef Q_OS_WIN
        ok = allowPowerChanges();
        if (simulatePower())
            qInfo("simulated shutdown: right %d", ok);
        else // not forced: Windows still asks about unsaved work in other programs
            ok = ok && ExitWindowsEx(EWX_POWEROFF, SHTDN_REASON_MAJOR_OTHER | SHTDN_REASON_FLAG_PLANNED);
#else
        if (simulatePower())
            qInfo("simulated shutdown");
        else
            ok = QProcess::startDetached("systemctl", {"poweroff"});
#endif
        if (ok)
            QCoreApplication::quit(); // tidily, which also gives the screen's HDR setting back
        else
            emit powerFailed(tr("The computer wouldn't shut down."));
    });
}

QString App::addToSteam()
{
    return Steam::message(Steam::addToLibrary(QCoreApplication::applicationFilePath()));
}

void App::keepAwake(bool on)
{
#ifdef Q_OS_WIN
    SetThreadExecutionState(on ? ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED : ES_CONTINUOUS);
#else
    Q_UNUSED(on)
#endif
}

QString App::urlToPath(const QUrl &url) const
{
    return url.isLocalFile() ? url.toLocalFile() : url.toString();
}

void App::setWindow(QWindow *w)
{
    m_window = w;
    qApp->installEventFilter(this);
    m_cursorTimer.start();
}

void App::setPadStyle(const QString &s)
{
    if (s != m_padStyle) {
        m_padStyle = s;
        emit inputModeChanged();
    }
}

void App::sendKey(int key, bool pressed, bool repeat)
{
    if (!m_window)
        return;
    m_injecting = true;
    if (pressed)
        setInputMode("pad");
    QKeyEvent e(pressed ? QEvent::KeyPress : QEvent::KeyRelease, key, Qt::NoModifier, QString(), repeat);
    QCoreApplication::sendEvent(m_window, &e);
    m_injecting = false;
}

void App::setInputMode(const QString &m)
{
    if (m != m_inputMode) {
        m_inputMode = m;
        emit inputModeChanged();
    }
    const bool hide = m != "mouse";
    if (hide != m_cursorHidden) {
        m_cursorHidden = hide;
        updateCursor();
    }
}

bool App::pointing() const { return m_inputMode == "mouse" && m_moved.isValid() && m_moved.elapsed() < 50; }

void App::updateCursor()
{
    if (m_cursorHidden)
        QGuiApplication::setOverrideCursor(Qt::BlankCursor);
    else
        while (QGuiApplication::overrideCursor())
            QGuiApplication::restoreOverrideCursor();
}

bool App::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_window) {
        if (e->type() == QEvent::KeyPress && !m_injecting) {
            setInputMode("keys");
        } else if (e->type() == QEvent::MouseMove) {
            // Windows sends moves for a mouse that hasn't moved when something
            // changes underneath it, which would steal focus from the pad.
            const QPointF p = static_cast<QMouseEvent *>(e)->globalPosition();
            if ((p - m_lastMouse).manhattanLength() > 3) {
                m_lastMouse = p;
                m_moved.start();
                setInputMode("mouse");
                m_cursorTimer.start();
            }
        } else if (e->type() == QEvent::MouseButtonPress || e->type() == QEvent::Wheel) {
            setInputMode("mouse");
            m_cursorTimer.start();
        }
    }
    return QObject::eventFilter(o, e);
}
