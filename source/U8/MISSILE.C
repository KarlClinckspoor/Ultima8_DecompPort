// flags: -P -3 -O -Ob -Oe -Og -Oi -Ol -Om -Ov -Z -G -k- -d -r-
// name: MISSILE.C

#include <stdlib.h>
#include "ITEM.H"
#include "TYPE.H"
#include "GRAVITY.H"
#include "MISSILE.H"

MissileTracker::MissileTracker(WorldPoint from, WorldPoint to, short speed, short gravity)
{
	int16 frames;
	int16 dx, dy, dz;

	this->gravity = gravity;
	if (this->gravity < 0)
		this->gravity = 0;
	if (this->gravity == 0)
		maxRange = 3000;
	else
		maxRange = speed * ((int16)(speed * 2) / this->gravity);

	dx = to.x - from.x;
	dy = to.y - from.y;
	dz = to.z - from.z;
	range = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
	range += abs(dx) + abs(dy);
	range >>= 1;

	frames = (int16)(range + (speed >> 1)) / speed;
	if (frames)
	{
		speedZ = (int16)(dz + ((int16)(this->gravity * frames * (frames - 1)) >> 1)) / frames;
		// Too steep: take more frames.
		if (speedZ > speed >> 2)
		{
			if (this->gravity && (speed >> 2) / this->gravity > frames)
				frames = (speed >> 2) / this->gravity;
			else if (speed > 3 && dz / (speed >> 2) > frames)
				frames = dz / (speed >> 2);
			speedZ = (int16)(dz + ((int16)(this->gravity * frames * (frames - 1)) >> 1)) / frames;
		}
		speedX = (int16)(dx + (frames >> 1)) / frames;
		speedY = (int16)(dy + (frames >> 1)) / frames;
	}
	else
	{
		speedX = speedY = 0;
		speedZ = dz >= 0 ? speed >> 2 : -(speed >> 2);
	}
	// BCC compiles this compare against the BP register instead of its speed >> 2 temp. BP is an address
	// in the 32K stack, above any speed: DOS never finds a throw too steep.
#ifdef __TURBOC__
	inRange = speedZ <= speed >> 2 && range <= maxRange;
#else
	inRange = range <= maxRange;
#endif
}

void MissileTracker::fire(unsigned short item)
{
	Item(item).hurl(speedX, speedY, speedZ, gravity);
}

// Throws a test copy of the flight and checks it lands within 50 of target.
unsigned char MissileTracker::isPathClear(unsigned short item, WorldPoint target)
{
	Process *p = Kernel::findValidProcess(item, (ProcessType)0x203);

	if (p)
		p->fail(0);
	p = new GravityTracker(item, speedX, speedY, speedZ, gravity, 200, &target);
	p->f_10 |= 4;
	p->process();
	WorldPoint loc = Item(item).getLoc();
	int16 distance = abs(loc.z - target.z) + (abs((int16)(loc.x - target.x)) + abs((int16)(loc.y - target.y)));
	return distance < 50;
}
