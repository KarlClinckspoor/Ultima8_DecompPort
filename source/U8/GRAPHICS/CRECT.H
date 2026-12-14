#ifndef CRECT_H
#define CRECT_H
#include "PORTCPP.H"

class Point;

class Point
{
public:
	int16 f_00;
	int16 f_02;

	Point(void);
	Point(short, short);
	void set(short, short);
};
SIZE_IS(Point, 4);

class Rect : public Point
{
public:
	int16 f_04;
	int16 f_06;

	Rect(void);
	Rect(short, short, short, short);
	void moveto(short, short);
	unsigned char moverel(short, short);
	int16 contains(Point);
	unsigned char contains(short, short);
	void clip(const Rect &);
	unsigned char intersects(const Rect &);
	int16 width(void);
	void set(short, short, short, short);
	int16 height(void);
};
SIZE_IS(Rect, 8);

#endif
