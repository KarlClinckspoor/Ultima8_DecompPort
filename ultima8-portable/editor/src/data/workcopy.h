// A copy of a game folder to work in, so that the game itself stays as it is.
#pragma once

#include <functional>

#include <QString>

namespace WorkCopy
{

// Copies everything in from to the folder to, which must be new or empty and not inside from. progress is told
// how much of how much is done and says whether to go on. On failure what was copied is taken away again.
bool make(const QString &from, const QString &to, const std::function<bool(qint64, qint64)> &progress, QString *error);

// "ENGLISH" beside it as "ENGLISH-edit", with a number when that is there.
QString suggestion(const QString &from);

}
