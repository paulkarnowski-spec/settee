#pragma once
#include <QByteArray>
#include <QString>

namespace Steam {
enum class Result { Added, AlreadyThere, NoSteam, SteamRunning, Failed };

QString installDir();
bool isRunning();
bool inBigPicture();
// Adds `exe` to shortcuts.vdf. Returns an empty array if `existing` can't be
// understood, in which case the file must be left alone.
QByteArray withShortcut(const QByteArray &existing, const QString &exe, const QString &launchOptions,
                        quint32 *appId, bool *alreadyThere);
Result addToLibrary(const QString &exe);
QString message(Result r);
}
