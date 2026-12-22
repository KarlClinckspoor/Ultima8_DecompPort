// flags: -P -3 -O -Ob -Oe -Og -Oi -Ol -Om -Ov -Z -G -k- -d -r-
// name: ANIMCLAS.C

#include "NPC.H"
#include "SCRATCHM.H"
#include "ANIMCACH.H"
#include "ANODE.H"
#include "ASTREAM.H"
#include "ANIMCLAS.H"

StandingLeap::StandingLeap(unsigned short npc, char d, WorldPoint *point) :
	AnimPrimitive(npc, ANIM_JUMP, d, 0, 0, 0)
{
	totalDist = 0;
	zDiff = 0;
	jumpFrames = 0;
	if (npc == 1)
	{
		start = avatar.getLoc();
		jumpFrames = AnimCache::getAnimStreamHeader(1, ANIM_JUMP).frames;
		if (point)
		{
			target = *point;
			zDiff = target.z - avatar.getZ();
		}
		AnimNode node;
		for (int16 i = 0; i < jumpFrames; i++)
		{
			AnimCache::getNode(1, ANIM_JUMP, avatar.getDir(), i, &node);
			totalDist += node.deltaDir * 4;
		}
#ifndef __TURBOC__
		// The original leaves target as the heap had it when the jump has none, and getPoint goes there
		// all the same: the port jumps straight ahead.
		if (!point)
		{
			char way = avatar.getDir();
			target.set(start.x + x8add[way] * totalDist, start.y + y8add[way] * totalDist, start.z);
		}
#endif
	}
}

// Spreads the move from start to target over the frames, and the height
// difference over the frames after the fifth.
WorldPoint StandingLeap::getPoint(WorldPoint point, char d, AnimNode node)
{
	int16 step = node.deltaDir * 4;
	int16 dx;
	int16 dy;
	char dz;

	if (!totalDist)
	{
		dx = x8add[d] * step;
		dy = y8add[d] * step;
#ifndef __TURBOC__
		// The original leaves dz unset here, so the height would be whatever was on the stack. Nothing in the
		// game gets here (only the Avatar jumps, and its jump covers ground), but a mod may.
		dz = node.deltaZ;
#endif
	}
	else
	{
		int32 x = ((int32)target.x - start.x) * step / totalDist;
		int32 y = ((int32)target.y - start.y) * step / totalDist;
		int16 frame = Npc::npcData[avatar.referent].animFrame;
		int32 z = node.deltaZ;
		if (frame > 5)
			z += (int32)zDiff / (jumpFrames - 5);
		dx = x;
		dy = y;
		dz = z;
	}
	WorldPoint result(point.x + dx, point.y + dy, point.z + dz);
	return result;
}
