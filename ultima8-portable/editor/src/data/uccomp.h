// The usecode compiler: a tree parsed from text (Ucparse) to instructions, by rules alone.
//
// Ucgen gives back the shipped bytes from what the decompiler recorded in the tree; this one
// knows only what the text says (the declarations, the expressions and statements) and chooses
// every opcode by the rules the original compiler followed: the operand's type and value, the
// intrinsic's signature, the frees a string or list needs. Test usecodeGenerate measures it by
// how many shipped routines, printed and parsed back, compile to their own bytes.
#pragma once

#include <QByteArray>
#include <QHash>
#include <QString>

#include "data/ucast.h"

class Usecode;

namespace Uccomp
{

// The longest string the game can show: it copies one into 10,240 bytes, with a byte more for each line it
// breaks it into, and stops with an error past that (source/U8/FORMAT.C).
constexpr int MaxText = 9000;

// What the text does not say about the routines it calls: the kind of result each gives
// (push_temp_byte, push_temp or push_temp_long), as the shipped calls take it. Keys: "i:<n>" for
// intrinsic n, "c:<class>::<offset>" for a routine.
struct Signatures
{
	QHash<QString, uint8_t> result;
	// Of each routine in the file ("<class>::<offset>"): the argument bytes its code reaches, and
	// the most any call or spawn of it passes (a spawn's object pointer included). 0: none seen.
	struct Args
	{
		int needs = 0;
		int passed = 0;
		bool borrows = false;	// a new routine that uses a string or list its caller frees
	};
	QHash<QString, Args> routines;
};
Signatures signatures(const Usecode &u);

// The key of a routine in Signatures::routines, as the text names it.
QString routineKey(int classId, int offset);
// The argument bytes a parsed routine's declarations reach.
int argumentBytes(const Ucast::Block &body);
// The bytes of locals its declarations take, for a routine with no `frame` line.
int localBytes(const Ucast::Block &body);
// Whether it is given strings or lists and does not declare them `own`.
bool borrows(const Ucast::Block &body);

// The routine's code, from `locals` (its `frame N;` line) to `end`. Empty with *error set if it
// cannot, and *line the statement's line in the text parsed. With sigs it also refuses what would
// compile to code that breaks the stack: calls of routines that are not there, too few or too
// many arguments, values of the wrong size, names not declared or outside the frame.
// An `after` block names the routine it is in: classId and start, as Uclink::Piece has it.
QByteArray compile(const Ucast::Block &body, const Signatures *sigs, QString *error, int *line = nullptr, int classId = -1, int start = 0);

}
