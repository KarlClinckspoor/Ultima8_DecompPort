// What a new adventure needs of the original's scripts: where the game begins, and a script for a new person.
#pragma once

#include <QByteArray>
#include <QString>

class UcNotes;
class World;

namespace Adventure
{

// A new game opens the map its starting save was made on. A usecode egg of this quality there, reached by the
// Avatar at once, runs class FIRST, which begins the story.
enum { StartEgg = 36, StartMap = 3, FirstClass = 1151 + StartEgg };

struct Start
{
	int map = -1, x = 0, y = 0, z = 0;
	bool valid() const { return map > 0; }
};

// Where the game begins, when FIRST is as startHere writes it; not valid for the original's or one written by hand.
Start start(const World &w);
// EUSECODE.FLX with FIRST putting the Avatar there and giving the player control. False with why when it cannot.
bool startHere(const World &w, const Start &at, QByteArray *file, UcNotes *after, QString *error);
// The egg that runs FIRST, on the map a new game opens; -1 when it is not there.
int startEgg(const World &w);

// EUSECODE.FLX with a class for character n, who says this name when looked at. The class's own name is made from it.
bool newPerson(const World &w, int n, const QString &name, QByteArray *file, UcNotes *after, QString *error);
// The same with the class taken away; false when another class calls it.
bool noPerson(const World &w, int n, QByteArray *file, UcNotes *after, QString *error);

}
