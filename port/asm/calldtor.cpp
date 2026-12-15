// calldtor.cpp: replaces CALLDTOR.ASM.
// Process::callDestructor runs the process's virtual destructor without freeing it (Borland's
// destructor flag 2): Process::terminate goes on to unlink the process, and the kernel frees its
// memory later. The assembly had no frame of its own and took the caller's this, which is the same
// process.
#include "PROCESS.H"

void Process::callDestructor(void)
{
	this->~Process();
}
