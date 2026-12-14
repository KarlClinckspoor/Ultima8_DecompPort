#ifndef SAVEGAME_H
#define SAVEGAME_H
#include "PORTCPP.H"

#include "CFILE.H"

// One saved game: every file in a folder packed into "u8save.NNN".
class SavedGames
{
public:
	char name[80];
	int16 number;
	BaseFile file;
	unsigned char isNew;

	SavedGames(void);
	void setNum(int16);
	void unpack(int16);
	void pack(int16, char *);
};

extern char *gameFileListId;

#endif
