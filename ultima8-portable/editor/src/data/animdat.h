// ANIM.DAT: each actor shape's animations, by action, direction and step (u8/animfile.cpp).
#pragma once

#include <QString>
#include <QVector>

#include <cstdint>

// One step of an animation in one direction (u8/anode.h, three 16-bit units of Borland bit
// fields from the low bit up).
struct AnimStep
{
	int frame = 0;			// the shape's frame
	bool special = false;	// run the type's special animation code
	int flagsHi = 0;
	int deltaZ = 0;
	int sfx = 0;
	int deltaDir = 0;		// distance moved, in steps of 4 world units
	bool onGround = false;
	int attackRange = 0;
	bool flipped = false;	// the frame is drawn mirrored about its hot spot
	bool callUsecode = false;
	bool flag80 = false;
};

// One action (u8/astream.h): its header flags and its steps for each of the 8 directions.
struct AnimAction
{
	int action = -1;
	int frames = 0;
	bool twoStep = false, attack = false, looping = false, unstoppable = false;
	bool looping2 = false, flag20 = false, flag40 = false, hanging = false;
	int repeat = 0;
	uint16_t header = 0;	// the second header word, raw
	QVector<AnimStep> steps[8];	// steps[dir][i]
};

class AnimDat
{
public:
	bool load(const QString &path, QString *error);
	// The shape's actions, in action order; empty when it has none.
	QVector<AnimAction> actions(int shape) const;

private:
	QByteArray data_;
};

// The decomp's name for an action number (u8/animcach.h), or "anim<n>".
QString animActionName(int action);
