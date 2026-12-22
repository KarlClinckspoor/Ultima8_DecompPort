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

// What the text does not say about the routines it calls: the kind of result each gives
// (push_temp_byte, push_temp or push_temp_long), as the shipped calls take it. Keys: "i:<n>" for
// intrinsic n, "c:<class>::<offset>" for a routine.
struct Signatures
{
	QHash<QString, uint8_t> result;
};
Signatures signatures(const Usecode &u);

// The routine's code, from `locals` (its `frame N;` line) to `end`. Empty with *error set if it
// cannot.
QByteArray compile(const Ucast::Block &body, const Signatures *sigs, QString *error);

}
