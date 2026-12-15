// flags: -P -3 -O -Ob -Oe -Og -Oi -Ol -Om -Ov -Z -G -k- -d
// name: GRAPHICS\CICRTC.C

#include <dos.h>
#include "CICRTC.H"

uint16 CrtcStatusPort;
uint16 CrtcAddressRegister;
uint16 CrtcDataRegister;
uint16 BiosSegment;

void InitializeCrtc(void)
{
	uint16 far *crtcPort = (uint16 far *)MK_FP(BiosSegment, 0x63);
	CrtcAddressRegister = *crtcPort;
	CrtcDataRegister = CrtcAddressRegister + 1;
	CrtcStatusPort = CrtcDataRegister + 5;
}
