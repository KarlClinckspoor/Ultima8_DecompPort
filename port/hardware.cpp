/* hardware.cpp: the checks at start (disk, memory, CPU, mouse), as HARDWARE.C made them, on the
   port's machine. Its int 21h function 36h is Borland's getdfree here (Exhume's, which reports
   room enough), the memory is the port's own heap (port/u8heap.cpp), the processor is a 386 or
   better, and the mouse driver is the port's (port/mousedrv.cpp). */
#include <dos.h>
#include "ERROR.H"
#include "CPROTMEM.H"
#include "HARDWARE.H"
extern "C" {
#include "port.h"
}

static char *hardwareErrors[5] =
{
	"\n\r\n\rERROR:  You must have at least %ldK bytes of hard drive space.\n\r"
	"ERREUR: Il vous faut au moins %ld octets disponibles sur le disque dur.\n\r"
	"FEHLER: Sie ben\x94tigen mindestens %ldK Bytes Festplattenspeicher.\n\r",
	"\n\r\n\rERROR:  You must have at least 3580K bytes of free memory.\n\r"
	"ERREUR: Il vous faut au moins 3580K d'octets do m\x82moire disponbile.\n\r"
	"FEHLER: Sie ben\x94tigen mindestens 3580K Bytes Speicherkapazit\x84t.\n\r",
	"\n\r\n\rERROR:  The existing memory is too fragmented.\n\r"
	"ERREUR: La m\x82moire existante est trop fragment\x82" "e.\n\r"
	"FEHLER: Die verf\x81gbare Speicherkapazit\x84t ist zu fragmentiert.\n\r",
	"\n\r\n\rERROR:  Pagan will not run on a 8088 or 80286 processor.\n\r"
	"ERREUR: Pagan ne peut \x88tre jou\x82 sur un microprocessor 8088 ou 80286.\n\r"
	"FEHLER: Pagan l\x84\xe1t sich nicht mit 8088 oder 80286 Prozessoren betreiben.\n\r",
	"\n\r\n\rERROR:  You must have a Microsoft(tm) compatible mouse driver installed.\n\r"
	"ERREUR: Il faut vous installer un gestionnaire souris.\n\r"
	"FEHLER: Kein Microsoft(tm) kompatibler Maustreiber gefunden.\n\r"
};

HardwareChecker::HardwareChecker(int32 diskSpace, int32 memory, int32 largestFragment, CPU cpu)
{
	minDiskSpace = diskSpace;
	minMemory = memory;
	minLargestFragment = largestFragment;
	minCpu = cpu;
}

// Free bytes on a drive (0 = current): int 21h function 36h's sectors per cluster, free clusters
// and bytes per sector.
int32 HardwareChecker::getHardDriveSpace(int16 drive)
{
	struct dfree df;
	uint16 sectorsPerCluster, bytesPerSector, freeClusters;
	int32 space;

	getdfree((unsigned char)drive, &df);
	sectorsPerCluster = (uint16)df.df_sclus;
	freeClusters = (uint16)df.df_avail;
	bytesPerSector = (uint16)df.df_bsec;
	space = (int32)sectorsPerCluster * bytesPerSector * freeClusters;
	return space;
}

int32 HardwareChecker::getTotalMemory(void)
{
	uint32 total, largest;
	unsigned short selectors;

	ProtMemoryManager::getMemStatus(total, largest, selectors);
	return total;
}

int32 HardwareChecker::getLargestMemoryFragment(void)
{
	uint32 total, largest;
	unsigned short selectors;

	ProtMemoryManager::getMemStatus(total, largest, selectors);
	return largest;
}

// The host is no 8086 or 286.
int16 HardwareChecker::getCpu(void)
{
	return CPU_386;
}

// int 33h function 0: AX FFFFh when a driver is there.
unsigned char HardwareChecker::mouseInstalled(void)
{
	uint16_t ax = 0, bx = 0, cx = 0, dx = 0;

	mouse_int33(&ax, &bx, &cx, &dx);
	return ax != 0;
}

unsigned char HardwareChecker::verifyAll(unsigned char verbose)
{
	unsigned char ok = 1;

	if (getHardDriveSpace(0) < minDiskSpace)
	{
		if (verbose)
			trace(TRACE_ALWAYS, hardwareErrors[0], minDiskSpace / 1024);
		ok = 0;
	}
	if (getTotalMemory() < minMemory)
	{
		if (verbose)
			trace(TRACE_ALWAYS, hardwareErrors[1]);
		ok = 0;
	}
	if (getLargestMemoryFragment() < minLargestFragment)
	{
		if (verbose)
			trace(TRACE_ALWAYS, hardwareErrors[2]);
		ok = 0;
	}
	if (getCpu() < minCpu)
	{
		if (verbose)
			trace(TRACE_ALWAYS, hardwareErrors[3]);
		ok = 0;
	}
	if (!mouseInstalled())
	{
		if (verbose)
			trace(TRACE_ALWAYS, hardwareErrors[4]);
		ok = 0;
	}
	return ok;
}
