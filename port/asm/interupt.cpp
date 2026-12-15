// interupt.cpp: replaces INTERUPT.ASM: the 8259 PICs' masks, and the end of an interrupt, by the same
// port accesses, which the port's PICs take (port/u8io.cpp). setInterrupt and getInterrupt, which
// nothing calls, are not here.
#include <stdint.h>
#include <dos.h>
#include "PORTCPP.H"
#include "INTERUPT.H"

#define PIC1	0x20	// the master's command port; its mask is PIC1 + 1
#define PIC2	0xA0	// the slave's
#define EOI	0x20

// The IRQ's bit in its PIC's mask. The assembly compared irq as a signed byte, so a negative one went
// to the master, and shifted a byte by it (shl bl, cl), the processor taking the count's low five
// bits: past 7 the bit is gone.
static uint8_t maskBit(int count)
{
	count &= 31;
	return count < 8 ? (uint8_t)(1 << count) : 0;
}

// void disableInterrupt(char irq): masks the IRQ line, with the interrupt flag off meanwhile.
void disableInterrupt(char irq)
{
	signed char n = (signed char)irq;
	unsigned port = n >= 8 ? PIC2 + 1 : PIC1 + 1;

	port_ints_save_off();
	outportb(port, inportb(port) | maskBit(n >= 8 ? n - 8 : n));
	port_ints_restore();
}

// void enableInterrupt(char irq): unmasks it.
void enableInterrupt(char irq)
{
	signed char n = (signed char)irq;
	unsigned port = n >= 8 ? PIC2 + 1 : PIC1 + 1;

	port_ints_save_off();
	outportb(port, inportb(port) & (uint8_t)~maskBit(n >= 8 ? n - 8 : n));
	port_ints_restore();
}

// void sendEoi(char irq): ends the interrupt, at the slave PIC too for IRQ 8 to 15.
void sendEoi(char irq)
{
	port_ints_save_off();
	if ((signed char)irq >= 8)
		outportb(PIC2, EOI);
	outportb(PIC1, EOI);
	port_ints_restore();
}
