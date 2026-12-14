#ifndef CAMERA_H
#define CAMERA_H
#include "PORTCPP.H"

#include "..\GLIB\PROCESS.H"
#include "BASECAM.H"
#include "DLIST.H"

class BaseFile;
class FastItem;
class Item;
class Vport;
class Zbuffer;

// The game view. _h and _v are the screen position of the view's corner,
// _x, _y, _z the world point it is centred on.
class Camera : public BaseCamera
{
public:
	Camera(void);
	virtual void show(void);
	virtual void show(short, short, short, short, unsigned char);
	virtual void slam(void);
	virtual void initPalette(void);
	static void add_items_to_list(void);
	static void renumber_shadow_squares(short, short);
	static void move_to(unsigned short, unsigned short, unsigned char, short);
	static int16 scrollTo(unsigned short, unsigned short, unsigned char, int16);
	static void drawBounds(Vport *);
	static void position(void);
	static void startQuake(short);
	static void stopQuake(void);
	static void slamQuake(void);
	static void invertScreen(unsigned char);
	static void setScreenInverted(unsigned char);
	static void setCenterOn(unsigned short);
	static void move_rel(int16, int16, int16);
	static void set_roof(short);
	static void find_new_roof(Item);
	static unsigned char roof_item_moved(void);
	static void init(void);
	static uint16 getX(void);
	static uint16 getY(void);
	static unsigned char getZ(void);
	static int16 roof(void);
	static int16 _h;
	static int16 _v;
	static unsigned char _moved;
	static unsigned char _drawn;
	static unsigned char lastShowFootpads;
	static int16 _roof;
	static uint16 roof_item_x;
	static uint16 roof_item_y;
	static unsigned char roof_item_z;
	static unsigned short centeredOn;
	static unsigned char needAnim;
	static uint16 globBounds;
	static uint16 globBoundsX;
	static uint16 globBoundsY;
	static char quakeMagnitude;
	static char quakeX;
	static char quakeY;
	static char quakeDX;
	static char quakeDY;
	static unsigned char displayListCount;
	static unsigned char disableDrawBit;
	static unsigned char drawUgliKolur;
	static unsigned char screenInverted;
	static unsigned char skipFrames;
	static ScreenArea _validarea;	// part of the screen still showing the right picture
	static uint16 _x;
	static uint16 _y;
	static unsigned char _z;
	static unsigned char catchingAvatar;
};

class CameraProcess : public Process
{
public:
	CameraProcess(void);
	virtual void process(void);
	virtual void fail(int32);
	virtual void load(BaseFile *);
	virtual void save(BaseFile *);
	virtual void postLoad(void);
};

// Scrolls the camera to a world point, speeding up and slowing down.
class ScrollProcessPlusPlus : public Process
{
public:
	int16 x;
	int16 y;
	int16 z;
	int16 destX;
	int16 destY;
	int16 destZ;
	int16 step;
	int16 steps;
	int16 errX;
	int16 errY;
	int16 errZ;
	int16 dx;
	int16 dy;
	int16 dz;
	int16 sx;
	int16 sy;
	int16 sz;
	int16 maxSpeed;
	int16 speed;

	ScrollProcessPlusPlus(unsigned short, unsigned short, unsigned char, int16);
	virtual void process(void);
};

// Scrolls the screen in a line to a world point, Bresenham style.
class ScrollProcess : public Process
{
public:
	int16 dx;
	int16 dy;
	int16 incStraight;
	int16 incDiagonal;
	int16 error;
	short destX;
	short destY;
	short x;
	short y;
	int16 speed;
	unsigned char octant;

	ScrollProcess(unsigned short, unsigned short, unsigned char, int16);
	virtual void process(void);
};

void initU8Camera(void);
void ScreenToWorldCoords(short, short, unsigned short &, unsigned short &);
void ScreenToWorldCoords(short, short, unsigned short &, unsigned short &, unsigned char &, FastItem *, unsigned char *);
void WorldToScreenCoords(unsigned short, unsigned short, short &, short &);
void SwapInt(int16 *, int16 *);
void Line(Vport *, int16, int16, int16, int16, unsigned char);

extern unsigned char hideEditorItems;
extern Camera *theCamera;
extern CameraProcess *theCameraProcess;
extern Zbuffer theZbuffer;

#endif
