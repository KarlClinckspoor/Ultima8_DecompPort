#ifndef MSGPROC_H
#define MSGPROC_H
#include "PORTCPP.H"

#include "CAFONT.H"
#include "CDLIST.H"

class PaganProcess;

// One message of the credits or quotes, scrolling up the screen.
class Msg : public Link
{
public:
	int16 indent;
	int16 highlight;
	int16 numLines;
	int16 y;
	char *text;
	int16 offScreen;
	int16 allShown;
	char *lines[20];
	PaganProcess *process;
	CacheFont font;
	CacheFont titleFont;
	unsigned char scroll;

	Msg(PaganProcess *, char *);
	void run(void);
	unsigned char scrolling(void);
	static uint16 fonttype;
	static unsigned char credits;
};

#endif
