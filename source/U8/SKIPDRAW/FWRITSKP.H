#ifndef FWRITSKP_H
#define FWRITSKP_H
#include "PORTCPP.H"

class Vport;

uint16 EstimateFastWriteSkip(Vport &, short, short, short, short, short);
int16 FastWriteSkip(Vport &, short, short, short, short, short, short, unsigned char *, short);

#endif
