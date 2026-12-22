// Parses the C-like text Ucdecomp prints (one construct a line) back into the Ucast tree.
#pragma once

#include <QString>

#include "data/ucast.h"

namespace Ucparse
{

// A routine's body as printed by Ucast::render, or as edited: blank lines, // comments and
// `} else if (...) {` are read too. False if it cannot be read, with *error saying why and *line
// the line (from 1).
bool parseBlock(const QString &text, Ucast::Block *out, QString *error, int *line = nullptr);

// The line without its // comment.
QString withoutComment(const QString &line);

}
