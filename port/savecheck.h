/* savecheck.h: whether a saved game can be loaded, asked before anything is changed for it
   (port/savecheck.cpp), and how a save is written. */
#ifndef SAVECHECK_H
#define SAVECHECK_H

#ifdef __cplusplus
extern "C" {
#endif
/* What is wrong with the saved game of a slot, in the player's words, or 0. */
const char *port_save_problem(int slot);
/* The same of a file by its host name. */
const char *port_save_file(const char *path);
/* Before the game starts, after plat_files_init: a game in progress (GAMEDAT) that would stop it is set
   aside under another name. What was done, in the player's words, or 0. */
const char *port_check_gamedat(void);

/* The bytes of one file of a save: what is wrong with them, or 0. */
const char *port_save_file_problem(const char *name, const unsigned char *bytes, long size);
const char *port_kernel_problem(const unsigned char *bytes, long size);	/* port/savefmt.cpp */

extern int port_write_failed;	/* WriteFile (port/asm/writfile.cpp) has met an error since it was last cleared */
extern int port_kept_changes;	/* StepFlexFile::commit could not write: its changes are still in the .$$$ file */
int port_replace_file(const char *from, const char *to);	/* DOS paths; from takes to's place; 0 when done */
#ifdef __cplusplus
}
#endif
#endif
