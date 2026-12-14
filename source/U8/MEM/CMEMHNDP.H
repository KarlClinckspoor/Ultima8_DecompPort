#ifndef CMEMHNDP_H
#define CMEMHNDP_H
#include "PORTCPP.H"

class MemHandle
{
public:
	PTRLONG f_00;
	unsigned char f_04;
	uint32 f_05;

	MemHandle(void);
	MemHandle(char *);
	MemHandle(uint32, unsigned char);
	~MemHandle(void);
	void alloc(uint32, unsigned char);
	void alloc(uint32, unsigned char, short);
	void alloc(uint32, unsigned char, char *);
	void free(short);
	void copy(MemHandle &);
	char *get_ptr(void);
	void init(char *, unsigned char);
	void init(MemHandle &);
	void take_ownership(MemHandle &);
	int16 is_valid(void);
};

#endif
