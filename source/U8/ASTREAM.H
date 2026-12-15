#ifndef ASTREAM_H
#define ASTREAM_H
#include "PORTCPP.H"

class AnimNode;

// The 4-byte header of one animation in anim.dat.
class AnimStreamHeader
{
public:
	uint16 frames : 8;
	uint16 twoStep : 1;
	uint16 attack : 1;
	uint16 looping : 1;
	uint16 unstoppable : 1;
	uint16 looping2 : 1;
	uint16 flag20 : 1;
	uint16 flag40 : 1;
	uint16 hanging : 1;
	uint16 repeat : 4;
	uint16 unk4 : 6;
	uint16 unk10 : 5;
	uint16 destroyActor : 1;

	AnimStreamHeader(void);
	unsigned char getFrames(void) { return frames; }
};

// One animation: its header and its frames for all 8 directions.
class AnimStream
{
public:
	AnimNode *nodes;
	AnimStreamHeader header;

	AnimStream(void) { nodes = 0; }
	~AnimStream(void) { free(); }
	void allocate(void);
	void setAnimNode(char, unsigned char, AnimNode *);
	void free(void);
};

#endif
