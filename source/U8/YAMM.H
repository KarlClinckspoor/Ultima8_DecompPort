#ifndef YAMM_H
#define YAMM_H
#include "PORTCPP.H"

class BaseFile;

#define YAMM_SIZE 20000

// Heap block header; a handle is the offset just past it.
struct YammBlock
{
	uint16 next;
	uint16 prev;
	uint16 pid;
	uint16 size;	// top bit set when free

	unsigned char isFree(void);
	uint16 getSize(void);
	void setFree(void);
	void setUsed(void);
	void grow(uint16);
	void setSize(uint16);
};
SIZE_IS(YammBlock, 8);

// List node: next handle, then the element (a string handle in string lists).
struct YammNode
{
	uint16 next;
	uint16 data;
};
SIZE_IS(YammNode, 4);

class Yamm
{
public:
	static void *resolve(unsigned short);
	static void setPid(unsigned short, unsigned short);
	static int16 flimFlam(char *);
	static int16 flimFlam(unsigned short);
	static void clean(unsigned short);
	static void scram(unsigned short);
	static void heyMan(void);
	static void damn(unsigned short, char *, unsigned short);
	static void shazamm(char *, unsigned short);
	static void load(BaseFile &);
	static void save(BaseFile &);
	static uint16 numBlocks;
	static char *buffer;
	static YammBlock *head;
	static uint16 currentUnkPid;
};

class YammList
{
public:
	uint16 list;
	uint16 size;
	unsigned char isString;

	YammList(void) { list = 0; }
	YammList(unsigned short, unsigned short, int16);
	void set(unsigned short l, unsigned short s, int16 str) { list = l; size = s; isString = str; }
	void kill(void);
	unsigned char traverse(unsigned short &);
	uint16 operator=(YammList &);
	void *operator[](int16);
	char *resolveString(unsigned short);
	void operator+=(unsigned short);
	void operator^=(unsigned short);
	void operator-=(unsigned short);
	int16 in(char *);
	void setElement(int16, char *);
	void changePid(unsigned short);
};

int16 initYamm(void);
void uninitYamm(void);
void printYammLongList(unsigned short);
void printYammIntList(unsigned short);
void printYammStringList(unsigned short);
void f7key(void);
void f10key(void);

#endif
