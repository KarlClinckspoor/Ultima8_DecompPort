#ifndef MISSILE_H
#define MISSILE_H
#include "PORTCPP.H"

class WorldPoint;

// Works out how to throw an item from one point to another.
class MissileTracker
{
public:
	int16 gravity;
	int16 range;
	int16 maxRange;
	uint16 speedX;
	uint16 speedY;
	int16 speedZ;
	unsigned char inRange;

	MissileTracker(WorldPoint, WorldPoint, short, short);
	void fire(unsigned short);
	unsigned char isPathClear(unsigned short, WorldPoint);
};

#endif
