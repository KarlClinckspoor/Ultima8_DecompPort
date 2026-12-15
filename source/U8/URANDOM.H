#ifndef URANDOM_H
#define URANDOM_H
#include "PORTCPP.H"

#include "RANDINT.H"

int16 urandom(int16);
void urandomize(void);
int16 rndRange(short, short);
unsigned char OneIn(short);

#endif
