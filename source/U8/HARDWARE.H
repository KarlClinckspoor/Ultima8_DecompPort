#ifndef HARDWARE_H
#define HARDWARE_H
#include "PORTCPP.H"

#include "..\GLIB\PROCESS.H"
#include "PROCMON.H"

enum CPU ENUM16
{
	CPU_0,
	CPU_8086 = 0,
	CPU_286 = 1,
	CPU_386 = 2
};

// The machine's minimum requirements, checked at startup.
class HardwareChecker
{
public:
	int32 minDiskSpace;
	int32 minMemory;
	int32 minLargestFragment;
	unsigned char pad_0c[2];
	CPU minCpu;

	HardwareChecker(int32, int32, int32, CPU);
	int32 getHardDriveSpace(int16);
	int32 getTotalMemory(void);
	int32 getLargestMemoryFragment(void);
	int16 getCpu(void);
	unsigned char mouseInstalled(void);
	unsigned char verifyAll(unsigned char);
};

#endif
