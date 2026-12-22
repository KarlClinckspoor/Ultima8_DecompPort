/* savefmt.h: DOS's KERNEL.DAT, read and written by the port (port/savefmt.cpp), so that its saved games
   and U8.EXE's are the same files. U8/KERNEL.C, whose load and save call these on the host, holds the
   rest of the format. */
#ifndef SAVEFMT_H
#define SAVEFMT_H
#include "PORTCPP.H"
#include <typeinfo>
#include "..\GLIB\PROCESS.H"
#include "FLEX.H"

/* A save holds addresses in the data segment of the program that wrote it: U8.EXE, or the replay build
   (U8RP.EXE), whose data lies elsewhere. The port reads both and writes U8.EXE's; with
   U8PORT_SAVE_FOR=replay in the environment it writes the replay build's, to compare the two. */
enum { SAVE_U8, SAVE_REPLAY, SAVE_BUILDS };

/* What an object holds, in order (port/savetable.cpp). */
enum SaveOpKind
{
	SV_END,
	SV_BYTES,	/* n bytes, the same in both */
	SV_VTABLE,	/* a virtual table's address, of member saveMembers[n] or (0) of the object */
	SV_KEPT,	/* a pointer that its load tests: null or not null */
	SV_INNER,	/* a pointer into the object itself */
	SV_DROPPED,	/* a pointer that no load reads: 0 in a save and after it */
	SV_DOS_PAD	/* n bytes that only DOS has */
};

struct SaveOp
{
	unsigned char kind;
	uint16 n;
};

struct SaveClass
{
	const char *name;
	const std::type_info *type;
	uint16 vtable[SAVE_BUILDS];
	uint16 hostSize;
	uint16 dosSize;
	const SaveOp *ops;
	void (*copy)(void *to, const void *from);
};

struct SaveName
{
	const char *name;
	uint16 at[SAVE_BUILDS];
};

extern const SaveClass saveClasses[];
extern const uint16 saveMembers[][SAVE_BUILDS];
extern const uint16 saveFinders[][SAVE_BUILDS];
extern const SaveName saveNames[];

#define SAVE_STATICS 157	/* the bytes of the kernel's variables in record 1 */

void port_check_save(char *name);	/* ends the game with a message if it cannot be loaded */
void port_save_statics(FlexFile &file, int16 record);
void port_load_statics(FlexFile &file, int16 record);
void port_save_sizes(FlexFile &file, int16 record);
void port_save_names(FlexFile &file, int16 record);
void port_load_names(FlexFile &file, int16 record);
void port_save_process(FlexFile &file, int16 record, Process *p);
void port_save_extra(FlexFile &file, Process *p);
Process *port_load_process(FlexFile &file, int16 record, uint16 &size);
void port_load_extra(FlexFile &file, int16 record, Process *p);

#endif
