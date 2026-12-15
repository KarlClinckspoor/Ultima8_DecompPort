#ifndef FLEXHAND_H
#define FLEXHAND_H
#include "PORTCPP.H"

#include "..\POLIB\INC\FLEX.H"
#include "HANDLER.H"

class FlexShapeHandler : public CacheHandler
{
public:
	uint16 startHandle;
	FlexFile *flexFile;

	FlexShapeHandler(int16, CacheNodeType, const char *);
	~FlexShapeHandler(void);
	char *get(uint16);
};

#endif
