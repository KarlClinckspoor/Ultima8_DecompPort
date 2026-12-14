#ifndef FLAG_H
#define FLAG_H
#include "PORTCPP.H"

// Usecode global flags: a 1024-byte bit array saved as flag.dat, with
// flagsym.dat naming each flag's bit position and width.
class GlobalFlag
{
public:
	static int16 get(int16, int16);
	static void set(int16, int16, int16);
	static void destroy(void);
	static void load(char *);
	static void save(char *);
	static char findFlag(char *, int16 &, int16 &);
	static char *flagSym;
	static int16 flagSymSize;
	static char *bits;
};

extern char *flagFileName;

#endif
