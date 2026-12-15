#ifndef SPRITE_H
#define SPRITE_H
#include "PORTCPP.H"

#include "..\GLIB\PROCESS.H"

// A short-lived item that plays its frames from first to last, then from last to end.
class Sprite : public Process
{
public:
	int16 firstFrame;
	int16 lastFrame;
	int16 endFrame;
	int16 frame;
	uint16 repeat;
	uint16 delay;
	unsigned char forward;
	unsigned char turned;

	Sprite(unsigned short, unsigned short, unsigned short, unsigned short, short, unsigned short, unsigned short, unsigned short, unsigned char);
	virtual void process(void);
};

int16 createSprite(short, short, short, short, short, short, unsigned short, unsigned short, unsigned char);
int16 createSprite(short, short, short, short, unsigned short, unsigned short, unsigned char);

#endif
