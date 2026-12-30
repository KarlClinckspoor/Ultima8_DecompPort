// Plays a scene without the game: where its characters are, which picture each shows, what is said, where the
// camera is and how dark the screen is, a tick of a thirtieth of a second at a time. It only reads the world, and
// keeps its own copies of the characters.
//
// The animations (ANIM.DAT) and the times are the game's (u8/animprim.c, u8/camera.c, u8/bark.c). Not the same: the
// way a character finds round things, and what only the game knows: usecode in a Code step is not run, nor a step whose
// character is known only there. Those are passed over and listed. Of an if, the first branch is played; what a loop
// holds, once.
#pragma once

#include <QHash>
#include <QMap>
#include <QString>
#include <QVector>

#include <utility>

#include "data/scene.h"
#include "data/world.h"

class ScenePlay
{
public:
	enum { TicksASecond = 30 };

	// from: the first step played; those before it are taken as done. map: where to play it when the scene does not say.
	ScenePlay(const World &world, const Scene &scene, int from, int map);
	// Why it cannot be played, or empty.
	QString problem() const { return problem_; }

	// A thirtieth of a second goes by; false when the scene is over.
	bool tick();
	bool over() const { return over_; }
	int ticks() const { return ticks_; }
	// The step it is at; as many as there are steps at the end.
	int step() const { return at_; }

	// The map the Avatar is on, which is the one seen.
	int map() const { return map_; }
	struct Actor
	{
		int item = -1;		// on its own map in the world
		int home = -1;		// that map
		int map = -1;
		int dir = 4;
		MapItem now;
	};
	const QMap<int, Actor> &actors() const { return actors_; }
	struct Said
	{
		int who;
		QString text;		// the page in sight
	};
	QVector<Said> said() const;
	int cameraX() const { return cam_[0]; }
	int cameraY() const { return cam_[1]; }
	int cameraZ() const { return cam_[2]; }
	// How far the screen is faded, 0 to 1, and to white or black.
	qreal faded() const { return faded_ / qreal(FadeTicks); }
	bool white() const { return white_; }

	// Heard since the last call: tunes and effects.
	struct Heard
	{
		bool music;
		int number;
	};
	QVector<Heard> takeHeard() { return std::exchange(heard_, {}); }
	// The steps passed over, and why; in words, together.
	const QMap<int, QString> &skipped() const { return skipped_; }
	QString skippedText() const;

private:
	enum { FadeTicks = 63 };

	// An animation being gone through (AnimPrimitive).
	struct Motion
	{
		int set = -1, dir = 0;
		int frame = -1, wait = 0;
		bool started = false;
	};
	// One square of 32 on the way somewhere; z: the ground there, or -1.
	struct Hop
	{
		int dx, dy, z;
	};
	// What a step has set going.
	struct Job
	{
		SceneStep step;
		bool waited = true;
		bool begun = false;
		Motion motion;
		int left = 0;			// times, or ticks
		QVector<Hop> path;		// of a walk
		int along = 0;			// units gone of its first
		QStringList pages;
		int still = 0;			// ticks to wait before going on
	};
	// The state of a character between animations (npcData).
	struct Legs
	{
		int last = -1;
		bool first = true;
	};

	void take(const SceneStep &s, int index);	// sets a step going
	void done(const SceneStep &s);				// takes it as done
	bool run(Job &job);							// a tick of it; false when it has ended
	bool animate(Actor &a, Motion &m, int *moved, int *rise);
	void stand(Actor &a, int dir);
	bool turned(Actor &a, Job &job);
	bool scroll(Job &job);
	Actor *actor(int who);
	int dirOf(const MapItem &it) const;
	QVector<Hop> way(const Actor &a, int x, int y) const;
	QByteArray anim(int shape, int set) const { return anims_.value(shape).value(set); }
	QStringList pagesOf(const QString &text, int *ticks) const;
	void skip(int index, const QString &why);
	bool passes(int index);						// a block's bounds, or a branch not taken
	void follow();

	const World &world_;
	Scene scene_;
	QMap<int, QMap<int, QByteArray>> anims_;
	QMap<int, Actor> actors_;
	QHash<int, Legs> legs_;
	QVector<Job> jobs_;
	QVector<Heard> heard_;
	QMap<int, QString> skipped_;
	QString problem_;
	int map_ = -1, at_ = 0, ticks_ = 0;
	int cam_[3] = {0, 0, 0};
	int camOn_ = 1;			// who the camera stays on; 0: nobody
	// A scroll under way (ScrollProcessPlusPlus).
	struct
	{
		int step = 0, steps = 0, err[3], d[3], s[3], speed = 1, most = 1;
	} scroll_;
	int faded_ = 0;
	bool white_ = false;
	bool over_ = false;
	bool taken_ = false;	// the step at_ is set going
	int untilDepth_ = -1;	// in a branch not taken: to the } of this depth
	int textSpeed_ = 5;
};
