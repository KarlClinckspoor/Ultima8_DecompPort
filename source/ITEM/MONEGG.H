#ifndef MONEGG_H
#define MONEGG_H
#include "PORTCPP.H"

#include "ITEM.H"

// An egg that hatches monsters. Its fields live in the item:
// quality = probability index << 11 | monster shape, mapArray = monster id << 3 | activity,
// npcArray low 3 bits = number of monsters.
class MonsterEgg : public Item
{
public:
	void hatch(void);
	int16 getMonId(void);
	void setMonId(short);
	int16 getActivity(void);
	void setActivity(short);
	int16 getShapeType(void);
	void setShapeType(short);
	int16 getNumMonsters(void);
	void setNumMonsters(short);
	int16 getProb(void);
	void setProb(short);
};

extern unsigned char chances[8];

#endif
