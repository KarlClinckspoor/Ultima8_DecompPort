#ifndef SCRIT_H
#define SCRIT_H
#include "PORTCPP.H"

class SearchCriteria
{
public:
	unsigned char data[32];

	SearchCriteria(short, ...);
	int16 cmdlen(short);
	void operator+=(SearchCriteria);
	operator char *(void) { return (char *)data; }
};

#endif
