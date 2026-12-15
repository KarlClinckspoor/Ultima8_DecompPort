/* cintlist.cpp: what the port keeps of EVENT/CINTLIST.C, the chain of interrupt vectors the game
   could install handlers into (getvect, setvect). The port installs none through it, and no other
   source names the list; what NEWGUMP.C needs is DoubleLinkedList's virtual destructor, which the
   shared headers had inline and CINTLIST.C's build emitted out of line, and with it the class's
   vtable. */
#include "CDLIST.H"

DoubleLinkedList::~DoubleLinkedList(void)
{
	kill();
}
