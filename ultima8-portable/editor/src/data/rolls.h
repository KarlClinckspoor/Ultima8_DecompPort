// ECREDITS.DAT and QUOTES.DAT: the text that rolls up the screen after the ending and from the main menu, stored
// scrambled (u8/pagan.cpp). Here its bytes 0, which end what comes at once, are new lines.
#pragma once

#include <QByteArray>
#include <QHash>
#include <QString>

namespace Rolls
{

// Scrambles it, or makes it plain again: it is the same.
QByteArray scrambled(QByteArray bytes);
// The text, without the @ that ends the file.
QString text(const QByteArray &file);
// The file for a text. Empty with why when a letter is not in the game's fonts, or it is too long.
QByteArray file(const QString &text, const QHash<QChar, uint8_t> &letters, QString *error);
// What the game would not get through; empty when nothing.
QString problem(const QByteArray &file);

}
