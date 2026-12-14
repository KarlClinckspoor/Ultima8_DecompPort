#ifndef UNITFILE_H
#define UNITFILE_H
#include "PORTCPP.H"

#include "CFILE.H"
#include "INTER.H"
#include "ITEMFIND.H"

enum SearchType ENUM16
{
	SearchType_0
};

class UnitFile : public BaseFile
{
public:
	char *load(char *);
	char *load(uint16);
	int16 getSize(uint16);
};

// Runs a usecode loop: each item found is written to a local
// in the running process's frame.
class Searcher
{
public:
	Data *data;
	uint16 local;
	ItemFinder *finder;

	~Searcher(void);
	int16 findFirst(char *, short, short, short, short, SearchType);
	int16 findNext(void);
};

#endif
