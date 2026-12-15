#ifndef SONARC_H
#define SONARC_H
#include "PORTCPP.H"

void incPtr(char *, int16);
int32 decompress(char *, int32, char *, int16);

extern "C" int16 pascal DCMP8(char *, char *);

#endif
