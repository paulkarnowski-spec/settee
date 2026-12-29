#include "steam.h"
#include "vdf.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSettings>
#ifdef Q_OS_WIN
#include <windows.h>
#include <tlhelp32.h>
#endif

namespace Steam {

QString installDir()
{
#ifdef Q_OS_WIN
    const QSettings reg("HKEY_CURRENT_USER\\Software\\Valve\\Steam", QSettings::NativeFormat);
    const QString p = reg.value("SteamPath").toString();
    return !p.isEmpty() && QDir(p).exists() ? QDir::cleanPath(p) : QString();
#else
    for (const char *c : {"/.steam/steam", "/.local/share/Steam",
                          "/.var/app/com.valvesoftware.Steam/.local/share/Steam"})
        if (QDir(QDir::homePath() + c + "/userdata").exists())
            return QDir::homePath() + c;
    return {};
#endif
}

bool isRunning()
{
#ifdef Q_OS_WIN
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE)
        return false;
    PROCESSENTRY32W pe;
    pe.dwSize = sizeof pe;
    bool found = false;
    for (BOOL ok = Process32FirstW(snap, &pe); ok && !found; ok = Process32NextW(snap, &pe))
        found = QString::fromWCharArray(pe.szExeFile).compare("steam.exe", Qt::CaseInsensitive) == 0;
    CloseHandle(snap);
    return found;
#else
    QFile f(QDir::homePath() + "/.steam/steam.pid");
    if (!f.open(QIODevice::ReadOnly))
        return false;
    QFile comm("/proc/" + QString::fromLatin1(f.readAll().trimmed()) + "/comm");
    return comm.open(QIODevice::ReadOnly) && comm.readAll().startsWith("steam");
#endif
}

bool inBigPicture()
{
    return qEnvironmentVariableIntValue("SteamTenfoot") == 1
        || qEnvironmentVariableIntValue("SteamDeck") == 1
        || qEnvironmentVariableIntValue("SteamGamepadUI") == 1;
}

static quint32 crc32(const QByteArray &d)
{
    quint32 c = ~0u;
    for (const char ch : d) {
        c ^= quint8(ch);
        for (int i = 0; i < 8; ++i)
            c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1)));
    }
    return ~c;
}

QByteArray withShortcut(const QByteArray &existing, const QString &exe, const QString &launchOptions,
                        quint32 *appId, bool *alreadyThere)
{
    QVector<VdfNode> root;
    if (!existing.isEmpty()) {
        const auto parsed = Vdf::parse(existing);
        if (!parsed)
            return {};
        root = *parsed;
    }
    if (root.isEmpty())
        root << VdfNode::map("shortcuts");
    if (root[0].type != VdfNode::Map || root[0].key.compare("shortcuts", Qt::CaseInsensitive) != 0)
        return {};

    const QByteArray quoted = '"' + QDir::toNativeSeparators(exe).toUtf8() + '"';
    int next = 0;
    for (auto &s : root[0].children) {
        next = std::max(next, s.key.toInt() + 1);
        VdfNode *e = s.find("exe");
        if (e && QByteArray(e->value).replace("\"", "").compare(QByteArray(quoted).replace("\"", ""), Qt::CaseInsensitive) == 0) {
            VdfNode *id = s.find("appid");
            *appId = id ? id->toUInt() : 0;
            *alreadyThere = true;
            return existing;
        }
    }
    *alreadyThere = false;
    *appId = crc32(quoted + "Settee") | 0x80000000u;
    const QByteArray dir = '"' + QDir::toNativeSeparators(QFileInfo(exe).path()).toUtf8() + '"';
    root[0].children << VdfNode::map(QByteArray::number(next), {
        VdfNode::integer("appid", *appId),
        VdfNode::string("AppName", "Settee"),
        VdfNode::string("Exe", quoted),
        VdfNode::string("StartDir", dir),
        VdfNode::string("icon", QDir::toNativeSeparators(exe).toUtf8()),
        VdfNode::string("ShortcutPath", ""),
        VdfNode::string("LaunchOptions", launchOptions.toUtf8()),
        VdfNode::integer("IsHidden", 0),
        VdfNode::integer("AllowDesktopConfig", 1),
        VdfNode::integer("AllowOverlay", 1),
        VdfNode::integer("OpenVR", 0),
        VdfNode::integer("Devkit", 0),
        VdfNode::string("DevkitGameID", ""),
        VdfNode::integer("DevkitOverrideAppID", 0),
        VdfNode::integer("LastPlayTime", 0),
        VdfNode::string("FlatpakAppID", ""),
        VdfNode::map("tags"),
    });
    return Vdf::write(root);
}

Result addToLibrary(const QString &exe)
{
    const QString base = installDir();
    if (base.isEmpty())
        return Result::NoSteam;
    // Steam holds shortcuts in memory and writes its own copy back on exit.
    if (isRunning())
        return Result::SteamRunning;

    int added = 0, present = 0;
    const QDir users(base + "/userdata");
    for (const QString &user : users.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (user == "0" || user == "anonymous")
            continue;
        const QString config = users.filePath(user) + "/config";
        if (!QDir(config).exists())
            continue;
        const QString path = config + "/shortcuts.vdf";
        QByteArray old;
        if (QFile::exists(path)) {
            QFile f(path);
            if (!f.open(QIODevice::ReadOnly))
                return Result::Failed;
            old = f.readAll();
        }
        quint32 id = 0;
        bool there = false;
        const QByteArray fresh = withShortcut(old, exe, "--fullscreen", &id, &there);
        if (fresh.isEmpty())
            return Result::Failed;
        if (there) {
            ++present;
        } else {
            if (!old.isEmpty()) {
                const QString backup = path + ".settee-backup";
                QFile::remove(backup);
                if (!QFile::copy(path, backup))
                    return Result::Failed;
            }
            QSaveFile f(path);
            if (!f.open(QIODevice::WriteOnly) || f.write(fresh) != fresh.size() || !f.commit())
                return Result::Failed;
            ++added;
        }
        QDir().mkpath(config + "/grid");
        const struct { const char *res, *suffix; } art[] = {
            {"portrait", "p"}, {"landscape", ""}, {"hero", "_hero"}, {"logo", "_logo"}};
        for (const auto &a : art) {
            const QString dst = QString("%1/grid/%2%3.png").arg(config).arg(id).arg(a.suffix);
            if (id && !QFile::exists(dst) && QFile::copy(QString(":/qt/qml/Settee/assets/steam/%1.png").arg(a.res), dst))
                QFile::setPermissions(dst, QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
        }
    }
    return added ? Result::Added : present ? Result::AlreadyThere : Result::NoSteam;
}

QString message(Result r)
{
    switch (r) {
    case Result::Added:        return QCoreApplication::translate("Steam", "Added. Settee will be in your library, under Non-Steam, next time Steam starts.");
    case Result::AlreadyThere: return QCoreApplication::translate("Steam", "Settee is already in your Steam library.");
    case Result::NoSteam:      return QCoreApplication::translate("Steam", "Couldn't find a Steam account on this PC. Sign in to Steam once, then try again.");
    case Result::SteamRunning: return QCoreApplication::translate("Steam", "Quit Steam completely first, then try again. Steam overwrites its shortcut list when it closes.");
    case Result::Failed:       return QCoreApplication::translate("Steam", "Couldn't update Steam's shortcut list, so it was left as it was.");
    }
    return {};
}

}
