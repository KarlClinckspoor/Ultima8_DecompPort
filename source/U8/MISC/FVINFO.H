#ifndef FVINFO_H
#define FVINFO_H
#include "PORTCPP.H"

class Point;
class Vport;

extern "C" int16 GetMaxShapeWidth(void *);
extern "C" int16 GetMaxShapeDepth(void *);
extern "C" int16 GetNumShapes(void *);
extern "C" void *GetShapeAddress(void *, int16);
extern "C" int16 SkipDraw(Vport *, int16, int16, void *);
extern "C" int16 SkipTransformDraw(Vport *, int16, int16, void *, void *);
void GetShapeInfo(char *, short, short &, short &, short &, short &);
extern "C" void TransformViewport(Vport);
extern "C" void Scale(void *);
unsigned char figureDiamond(Point, Point, Point &, Point &, Point &, Point &);
void DrawDiamond(Vport *, short, short, short, short, unsigned char);
void DrawFilledDiamond(Vport *, short, short, short, short, unsigned char);

#endif
