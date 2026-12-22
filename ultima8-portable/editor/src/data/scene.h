// Scenes: a cutscene played in the game's world, as a list of steps ("Devon walks here", "he says
// this", "the screen goes dark"), and the usecode made from it.
//
// A scene has a usecode egg class of its own (1151 + the egg's quality), one the game leaves empty.
// The class is made whole from the steps each time, helpers included, so it calls nothing of the
// game's own classes, whose routines move when they are edited and differ between languages. The steps
// are kept in EUSECODE.notes.json (UcNotes::scenes).
#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

#include "data/ucnotes.h"

class Usecode;
class World;

struct SceneStep
{
	enum Kind
	{
		Walk,		// who walks to x, y, z; b: put there in the end if the way is blocked
		Place,		// who is at x, y, z of map at once
		Turn,		// who turns to direction a (0 up and right on the screen, clockwise), or to the character b when a is -1
		Animate,	// who does the animation a (Scenes::animationName), b times
		Say,		// who says text
		Wait,		// a tenths of a second
		CameraTo,	// the view moves to x, y, z in a tenths of a second
		CameraOn,	// the view goes to who and stays on them
		FadeOut,	// to black, or to white when a is 1
		FadeIn,		// from it
		Music,		// tune a
		Sound,		// effect a
		SetFlag,	// global flag a to b (0 or 1)
		Code,		// lines of usecode (text)
		KindCount
	};
	Kind kind = Wait;
	int who = 1;
	int x = 0, y = 0, z = 0, map = 0;
	int a = 0, b = 0;
	bool wait = true;	// the next step waits for this one to end
	QString text;

	// Whether the step has these.
	static bool hasWho(Kind k) { return k <= Say || k == CameraOn; }
	static bool hasPlace(Kind k) { return k == Walk || k == Place || k == CameraTo; }
	static bool canWait(Kind k) { return k == Walk || k == Turn || k == Animate || k == Say || k == CameraTo; }
	bool operator==(const SceneStep &o) const;
};

struct Scene
{
	int classId = -1;
	QString name;		// up to 8 letters, digits and _: the class's name
	int onceFlag = -1;	// the global flag that says it has played, or -1: it plays each time
	int ifFlag = -1;	// it plays only when this flag is ifValue, or -1
	int ifValue = 1;
	QVector<SceneStep> steps;

	bool operator==(const Scene &o) const;
	QJsonObject toJson() const;
	static Scene fromJson(int classId, const QJsonObject &o);

	// The usecode class's text. lines: for each step, the line (from 1) its code starts on.
	QString source(QVector<int> *lines = nullptr) const;
};

namespace Scenes
{

// A name for each kind ("walk"), as the file has it.
QString kindName(SceneStep::Kind kind);
// What an animation is, or empty for one the game cannot be asked for (Npc::doAnim halts) or that makes
// no sense by itself.
QString animationName(int animation);
// The characters: their numbers, and the map each is on.
QMap<int, int> characters(const World &w);
// The eggs that start the scene: map and item.
QVector<QPair<int, int>> eggs(const World &w, int classId);
// What would go wrong in the game, in plain words.
QStringList warnings(const World &w, const Scene &scene);
// Usecode egg classes with no code: those a scene can have.
QVector<int> freeClasses(const Usecode &u);
// A global flag no usecode reads or writes and no scene has, or -1.
int freeFlag(const Usecode &u, const UcNotes &notes);
// Why name cannot be a scene's, or empty.
QString whyNotName(const Usecode &u, int classId, const QString &name);

// The usecode and notes with the scene's class made from its steps, whatever the class had; the notes
// have the scene too. False with *error, and *step the step that is wrong (-1: none).
bool build(const Usecode &u, const UcNotes &notes, const Scene &scene, QByteArray *file, UcNotes *after, QString *error, int *step);
// The same with the scene's class emptied and the scene forgotten.
bool remove(const Usecode &u, const UcNotes &notes, int classId, QByteArray *file, UcNotes *after, QString *error);
// The class is not what the steps make: it was changed in Source.
bool changedByHand(const Usecode &u, const UcNotes &notes, const Scene &scene);

}
