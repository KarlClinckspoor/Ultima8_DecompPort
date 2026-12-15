#ifndef ANODE_H
#define ANODE_H
#include "PORTCPP.H"

// One frame of an animation in one direction.
class AnimNode
{
public:
	uint16 frame : 11;
	uint16 special : 1;		// run the type's special animation code
	uint16 flagsHi : 4;
	int16 deltaZ : 8;
	uint16 sfx : 8;
	int16 deltaDir : 9;			// distance moved, in steps of 4 world units
	uint16 onGround : 1;
	uint16 attackRange : 3;
	uint16 flipped : 1;
	uint16 callUsecode : 1;
	uint16 flag80 : 1;

	void initialize(void);
	void operator=(AnimNode &);
};
SIZE_IS(AnimNode, 6);

#endif
