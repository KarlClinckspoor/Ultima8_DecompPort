#ifndef RANDINT_H
#define RANDINT_H
#include "PORTCPP.H"

extern "C" int16 RandInt(void);
extern "C" int16 Ultima5Random(int16, int16);
extern "C" void SetRandomSeed(int32);
extern "C" int32 GetRandomSeed(void);
extern "C" int16 PseudoRandom(int16);

#endif
