// The names the editor shows: the maps' and shapes' names the user gave (the open game's GameNames,
// changed by Editor::editNames, and written to and read from a text file), and the name an item goes
// by everywhere: what it says when looked at, else its shape's name, else its usecode class.
#pragma once

#include <QString>

#include <memory>

#include "data/gamenames.h"

class World;
struct MapItem;

namespace Names
{

// The open game's names, which everything here goes by.
void use(std::shared_ptr<const GameNames> names);
// Those the editor kept in its settings before it had a file beside the game.
GameNames fromSettings();
// A flag's name and notes, as given by the user.
GameNames::Flag flag(int bit, int width);

// A map's name, or empty.
QString mapName(int map);
// "5 · Tenebrae", or "Map 5".
QString mapLabel(int map);
// The same, short: "5 · Tenebrae", or "5".
QString mapShort(int map);

// The name given to a shape, or empty.
QString shapeName(int shape);

// Whether items go by their full names (the names they have once the story has got far enough)
// or by what the saved game's flags make them say.
bool fullNames();
void setFullNames(bool full);

// What the item goes by: its look name, else its shape's name, else its class name made
// readable ("DOOR_NS" is "door ns"), else its family.
QString itemName(const World &world, int map, const MapItem &item);
// The name and, when the name is not just the class, the class and shape: "key — KEY (shape 82:0)".
QString itemLabel(const World &world, int map, const MapItem &item);
// A rich tooltip for the item at index item on map: its name, where it is and how big, and in
// plain words what its fields mean for its kind (an egg's job, a door's lock, an NPC's numbers).
QString itemTooltip(const World &world, int map, int item);

// The text file: "map N = name" and "shape N = name" lines. Reading it adds to and replaces
// those in names; returns false and says why when the file cannot be used.
bool write(const QString &path, QString *error);
bool read(const QString &path, GameNames *names, int *count, QString *error);

}
