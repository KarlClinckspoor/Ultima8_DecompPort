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
	// Of a step of the game's own scenes only:
	QString by;		// who, when that is only known while the game runs ("arg_6", "&local_2"); who is then -1
	int depth = 0;		// how many blocks it is in
	int from = -1, lines = 0;	// the lines of its routine it was read from; -1: a new one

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
	int routine = -1;	// one of the game's own (Scenes::open): where the routine that plays it starts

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
// notes: those it has a scene for are taken, though the usecode has nothing (it was put back as it was).
QVector<int> freeClasses(const Usecode &u, const UcNotes &notes = UcNotes());
// A global flag no usecode reads or writes, no scene has and that is off in flags (FLAG.DAT), or -1.
int freeFlag(const Usecode &u, const UcNotes &notes, const QByteArray &flags = QByteArray());
// The letters the open game's fonts have (Language::letters), for what is said; until told, all of CP437.
void setLetters(const QHash<QChar, uint8_t> &letters);
const QHash<QChar, uint8_t> &knownLetters();
// Why the game cannot show text said by a character, or empty.
QString whyNotSaid(const QString &text);
// Why name cannot be a scene's, or empty.
QString whyNotName(const Usecode &u, int classId, const QString &name);

// The usecode and notes with the scene's class made from its steps, whatever the class had; the notes
// have the scene too. False with *error, and *step the step that is wrong (-1: none).
bool build(const Usecode &u, const UcNotes &notes, const Scene &scene, QByteArray *file, UcNotes *after, QString *error, int *step);
// The same with the scene's class emptied and the scene forgotten.
bool remove(const Usecode &u, const UcNotes &notes, int classId, QByteArray *file, UcNotes *after, QString *error);
// The class is not what the steps make: it was changed in Source.
bool changedByHand(const Usecode &u, const UcNotes &notes, const Scene &scene);

// ---- The game's own scenes ----
//
// Those are usecode like any other. A routine is opened as steps line by line: a line that does what a kind of
// step does is that step, and any other is a Code step, the ends of blocks too. Put back, a line that was not
// changed is as it was, and a changed one keeps all of it that the step does not say.

struct Played
{
	int classId = -1;
	int start = 0;
	int nth = 0;		// in its class: the same when the routines before it grow
	QString name;		// of its routine
};
// The class's routines that take the Avatar's control away and do at least three things a scene does.
QVector<Played> played(const Usecode &u, int classId);
bool open(const Usecode &u, int classId, int start, Scene *out, QString *error);
// Where in the class's code each step begins, then where the last ends; end: where the routine does. False when that
// cannot be told, as when the class is not what the steps make. For the game's own scenes and the editor's.
bool places(const Usecode &u, const Scene &scene, QVector<int> *starts, int *end);
// The step a script is in whose next instruction is at offset; as many as there are steps after the last, -1 before
// the first.
int stepAt(const QVector<int> &starts, int offset);
// A usecode step with nothing in it but comments: no line of the routine.
bool says(const SceneStep &step);
// The usecode with the routine made from the steps. False with *error, and *step the step that is wrong (-1: none).
bool put(const Usecode &u, const UcNotes &notes, const Scene &scene, QByteArray *file, UcNotes *after, QString *error, int *step);

}
