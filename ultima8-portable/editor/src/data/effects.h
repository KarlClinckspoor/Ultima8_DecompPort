// The sound effects (SOUND/SOUND.FLX): record n is effect n, packed as the voices are (data/voices.h). Record 0
// has their names, eight letters each; the game does not read it.
#pragma once

#include <QByteArray>
#include <QStringList>

namespace Effects
{

enum { Places = 256, NameBytes = 8 };

QStringList names(const QByteArray &record0);

}
