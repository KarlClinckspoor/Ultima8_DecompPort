// Making frames for U8SHAPES.FLX: from images, and back into the bytes the game draws
// (xcache/shaphand.h, u8/skipdraw.h), with checks for what the game cannot draw.
//
// A shape record: max width, max height, frame count (16 bits each), then 6 bytes a frame: a
// 32-bit offset from the record's start (the game sets its top bit itself; the shipped files
// have it set) and a 16-bit size. The frame there: 8 bytes the game overwrites when it loads the
// frame (its shape and frame numbers and 4 unused), then the header (compression, width, height,
// x and y hot spot), one 16-bit offset a row (from that offset's own place), and the rows: skip,
// run pairs, each run followed by its pixels, adding up to exactly the width.
#pragma once

#include <QImage>
#include <QString>
#include <QStringList>
#include <QVector>

#include "data/shapes.h"

namespace Sprites
{

// The largest frame written: a row's transparent gap longer than 255 needs a run of no pixels,
// which the game's translucent drawing turns into 65536 (u8/sddxf.cpp). The height is kept to
// twice the screen's.
// An item shows frames 0 to 255 (its frame is a byte); NPCs' animations use more (the Avatar has
// 1550), up to what the game's 16-bit frame table size holds.
enum { MaxWidth = 255, MaxHeight = 400, MaxRun = 127, ItemFrames = 256, MaxFrames = 5460, MaxFrameBytes = 65535 };

// The first shapes a new one can safely take: 855 to 1023 are unused, and from 1024 a shape's
// usecode class would be an NPC's or an egg's (shapes 1024 + npc and 1151 + quality).
enum { FirstFree = 855, LastSafe = 1023 };

// Builds the frame's pictures from its pixels.
void makeImages(Frame &f, const Palette &palette);

// A frame from an image: each pixel the nearest palette colour, transparent below half alpha.
// offPalette counts the pixels whose colour was far from any in the palette.
Frame fromImage(const QImage &image, int xoff, int yoff, const Palette &palette, int *offPalette = nullptr);

// The frame for a PNG: its pixels as colour numbers with the game's palette, so that colours that look
// alike stay apart; one number the frame does not use is the transparent one. (A frame that uses all 256
// goes as true colour.) fromImage reads the numbers back when the image still has that palette.
QImage toImage(const Frame &f, const Palette &palette);

// An empty frame of this size, transparent, with its hot spot at the bottom middle.
Frame blank(int width, int height, const Palette &palette);

// What the game would do wrong with the frame (errors: it cannot be written) and what may look
// wrong (warnings), for a shape with type t.
struct Check
{
	QStringList errors;
	QStringList warnings;
};
Check check(const Frame &f, const TypeInfo &t);
Check checkShape(int shape, const QVector<Frame> &frames, const TypeInfo &t);

// ---- Records like a shape's that are no shape: pictures of the interface, fonts, the mouse pointer ----
// Their frames, all of them (a missing one is empty).
QVector<Frame> framesOf(const QByteArray &record, const Palette &palette);
enum { ScreenWidth = 320, ScreenHeight = 200 };
// The record; each frame packed or not, as it says. Empty with why.
QByteArray encodeRecord(const QVector<Frame> &frames, QString *error);

// The shape record holding frames, or empty with error saying why.
QByteArray encodeShape(int shape, const QVector<Frame> &frames, QString *error = nullptr);

}
