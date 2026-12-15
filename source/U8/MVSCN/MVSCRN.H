#ifndef MVSCRN_H
#define MVSCRN_H
#include "PORTCPP.H"

class Vport;

// Scroll a viewport's contents by the given number of pixels.
extern "C" void MoveScreenUp(Vport *, int16);
extern "C" void MoveScreenDown(Vport *, int16);
extern "C" void MoveScreenLeft(Vport *, int16);
extern "C" void MoveScreenRight(Vport *, int16);
extern "C" void MoveScreenUpLeft(Vport *, int16, int16);
extern "C" void MoveScreenUpRight(Vport *, int16, int16);
extern "C" void MoveScreenDownLeft(Vport *, int16, int16);
extern "C" void MoveScreenDownRight(Vport *, int16, int16);

void MoveScreen(Vport *, short, short);

#endif
