#ifndef IWRITSKP_H
#define IWRITSKP_H
#include "PORTCPP.H"

class Vport;

// Builds a skip table: a header, one offset per row (from the entry
// itself), then for each row
// alternating skip and run counts, each followed by the run's pixels.
class FastSkipMaker
{
public:
	unsigned char *start;
	short *rowOffset;
	unsigned char *out;
	uint16 x;
	uint16 y;
	uint16 width;
	uint16 height;

	FastSkipMaker(unsigned char *, short, short, short, short);
	int16 skip_to(short, short);
	int16 add_run(short, unsigned char *);
	uint16 measure_run(short);
	int16 add_skip(short);
	uint16 measure_skip(short);
	uint16 measure_skip_to(short, short);
};

// Walks a rectangle of a Vport, finding runs of pixels that are not the
// skip colour.
class ShapeScanner
{
public:
	int16 left;
	int16 top;
	int16 right;
	int16 bottom;
	unsigned char *pos;
	int16 lineSkip;
	int16 x;
	int16 y;
	int16 runLength;
	unsigned char skipColor;

	ShapeScanner(Vport &, short, short, short, short, short);
	unsigned char find_segment(void);
};

#endif
