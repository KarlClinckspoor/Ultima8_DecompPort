#ifndef AHEADER_H
#define AHEADER_H
#include "PORTCPP.H"

#include "ITEM.H"
#include "ANIMCACH.H"

// Offsets of a shape's animations in anim.dat, one per AnimSet.
class AnimHeader
{
public:
	uint32 data[64];

	AnimHeader(void) { clear(); }
	void clear(void);
	Boolean hasAnim(AnimSet anim) { return data[anim] != 0; }
	void setAnim(AnimSet anim, int32 offset) { data[anim] = offset; }
	void clearAnim(AnimSet anim) { data[anim] = 0; }
	Boolean isData(void);
};
SIZE_IS(AnimHeader, 256);

#endif
