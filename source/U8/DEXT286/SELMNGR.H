#ifndef SELMNGR_H
#define SELMNGR_H
#include "PORTCPP.H"

// Hands out LDT selectors from a ring of descriptors free at startup.
class SelectorManager
{
public:
	static void init(void);
	static void uninit(void);
	static unsigned short allocateSelector(void);
	static void deallocateSelector(unsigned short);
	static void setupDescriptor(unsigned short, uint32);
	static void setupDescriptor(unsigned short, uint32, uint32);
	static void remapBase(uint32, uint32);
	static unsigned short selectorStart;
	static unsigned short selectorCount;
	static unsigned short currentSelectorCount;
	static unsigned short globalSel;
};

#endif
