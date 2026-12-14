#ifndef CICRTC_H
#define CICRTC_H
#include "PORTCPP.H"

void InitializeCrtc(void);

extern uint16 CrtcStatusPort;
extern uint16 CrtcAddressRegister;
extern uint16 CrtcDataRegister;
extern uint16 BiosSegment;

#endif
