#ifndef WRITSKP_H
#define WRITSKP_H
#include "PORTCPP.H"

#include "IWRITSKP.H"

class Vport;

// Bit 0 of the flags word in the table header: runs may be RLE coded.
#define SKIP_RLE	1

// A skip table that can share identical rows and RLE code its runs.
class SkipMaker : public FastSkipMaker
{
public:
	short *firstRow;
	unsigned char *blankRow;

	SkipMaker(unsigned char *, short, short, short, short, unsigned short);
	int16 skip_to(short, short);
	unsigned char segment_can_rle(short, unsigned char *);
	int16 add_non_rle_run(short, unsigned char *);
	uint16 measure_non_rle_run(short);
	int16 add_rle_run(short, unsigned char *);
	uint16 measure_rle_run(short, unsigned char *);
	void optimize(void);
};

uint16 EstimateWriteSkip(Vport &, short, short, short, short, short, unsigned short);
int16 WriteSkip(Vport &, short, short, short, short, short, short, unsigned char *, short, unsigned short);

#endif
