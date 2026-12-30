// Code generation: the Ucast tree back to usecode instructions.
//
// This first version takes its choices from what the decompiler recorded in the tree (which
// opcode made a value, what a statement hid), so it measures how much of the shipped code the
// tree can give back, byte for byte. Uccomp compiles text (trees with nothing recorded) by rules.
#pragma once

#include <QByteArray>
#include <QHash>
#include <QString>

#include "data/ucast.h"

namespace Ucgen
{

// The routine's code: `locals` (when hasFrame), the statements, then `end`. Branches are relative,
// so the bytes do not depend on where the routine sits. Empty with *error set if it cannot.
// An `after` block names the routine it is in: its class and start.
// at: where in the code each statement begins.
QByteArray generate(const Ucast::Block &body, bool hasFrame, int frame, QString *error, int classId = -1, int start = 0,
	QHash<const Ucast::Stmt *, int> *at = nullptr);

}
