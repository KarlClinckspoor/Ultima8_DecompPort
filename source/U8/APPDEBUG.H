#ifndef APPDEBUG_H
#define APPDEBUG_H
#include "PORTCPP.H"

int16 howManyFreeHandles(void);
void standardDebug(char *, int16);
void initDebug(void);
void applicationGarbageCollect(unsigned char);
void applicationOutOfMemory(unsigned short);

#endif
