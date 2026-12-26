// ANIM.DAT: the animations of characters and monsters (u8/animfile.h). A table of 2048 offsets, by shape, to a
// table of 64 offsets, by animation (AnimSet); there 4 bytes of flags, the first the number of steps, and then
// for each of 8 directions its steps, 6 bytes each.
#pragma once

#include <QByteArray>
#include <QMap>
#include <QString>

namespace Anims
{

enum { ShapeCount = 2048, SetCount = 64, Directions = 8, HeadBytes = 4, StepBytes = 6, MostSteps = 255 };

// One picture of an animation, in one direction (AnimNode).
struct Step
{
	int frame = 0;		// of the shape
	bool special = false;	// runs the game's own code for the shape
	int high = 0;		// 4 bits the game does not look at
	int dz = 0;		// rises or falls by this much
	int sound = 0;		// a sound effect; 0: none
	int distance = 0;	// moves on by this many steps of 4 units
	bool onGround = false;
	int reach = 0;		// strikes this far; 0: not
	bool flipped = false;
	bool callsScript = false;	// the shape's usecode hears of it (the event "anim")
	bool last = false;	// a bit the game does not look at

	static Step decode(const char *p);
	void encode(char *p) const;
	bool operator==(const Step &o) const;
};

// An animation as the file has it.
using Set = QMap<int, QByteArray>;	// by AnimSet
using All = QMap<int, Set>;		// by shape

bool read(const QByteArray &file, All *out, QString *error);
QByteArray write(const All &all);

inline int steps(const QByteArray &anim) { return anim.isEmpty() ? 0 : uint8_t(anim[0]); }
Step step(const QByteArray &anim, int direction, int n);
void setStep(QByteArray *anim, int direction, int n, const Step &s);
// With this many steps: those added are like the last one, but for what they do.
QByteArray resized(const QByteArray &anim, int steps);
// What the game uses it for ("walk"), or empty for one it does not start itself.
QString name(int set);
// The highest frame it shows, of all directions.
int lastFrame(const QByteArray &anim);

// The same as a flex file, a record a shape, for what compares and joins those.
QByteArray asFlex(const QByteArray &file, QString *error);
QByteArray fromFlex(const QByteArray &flex, QString *error);

}
