// INTERUPT: the port's game/u8/interupt.cpp, included here as it is (picMask is a file-scope
// static). On DOS disableInterrupt / enableInterrupt read-modify-write the 8259 mask registers
// (ports 21h and A1h) and sendEoi writes 20h to the command ports; the fuzzer's DOS side runs
// them against a model of the two PICs (gen_misc.Pic8259), whose state is the two masks. The
// port keeps the mask in picMask, bit n for IRQ n: its low byte is the master's mask, its high
// byte the slave's, the same two bytes, which the fuzzer sets before a call and compares after.
#include "interupt.cpp"

#include "fuzzhost.h"

FZ_GLOBAL(pic_mask, picMask);

FZ_EXPORT void fz_disableInterrupt(int8_t irq)
{
	disableInterrupt((char)irq);
}

FZ_EXPORT void fz_enableInterrupt(int8_t irq)
{
	enableInterrupt((char)irq);
}

FZ_EXPORT void fz_sendEoi(int8_t irq)
{
	sendEoi((char)irq);
}
