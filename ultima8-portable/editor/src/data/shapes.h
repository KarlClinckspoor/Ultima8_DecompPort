// Shapes (U8SHAPES.FLX), their type flags (TYPEFLAG.DAT) and the palette (U8PAL.PAL).
#pragma once

#include <QImage>
#include <QMap>
#include <QMutex>
#include <QString>
#include <QVector>

#include <cstdint>
#include <memory>
#include <vector>

#include "data/flex.h"

// Shape families (item/type.h).
enum Family
{
	FamilyGeneric = 0,
	FamilyQuality = 1,
	FamilyQuantity = 2,
	FamilyGlobEgg = 3,
	FamilyUsecodeEgg = 4,	// UNKEGG: hatching runs usecode class quality + 1151
	FamilyBreakable = 5,
	FamilyContainer = 6,
	FamilyMonsterEgg = 7,
	FamilyTeleportEgg = 8,
	FamilyReagent = 9,
};

QString familyName(int family);

// One 8-byte TYPEFLAG.DAT record, unpacked (item/type.h, TypeFlag: Borland bit fields from the
// low bit up, two 16-bit units, then weight and volume).
struct TypeInfo
{
	bool fixed = false, solid = false, sea = false, land = false, occl = false, bag = false;
	bool damaging = false, noisy = false, draw = false, ignore = false, roof = false, trans = false;
	bool editor = false, explode = false, unknown1 = false, unknown2 = false;
	uint8_t family = 0, equipType = 0, xSize = 0, ySize = 0, zSize = 0;
	uint8_t animType = 0, animData = 0, animSpeed = 0, weight = 0, volume = 0;

	static TypeInfo decode(const char *p);
	// Back into the 8 bytes decode reads; bits it does not know of are kept from p.
	void encode(char *p) const;
	bool isEgg() const;
	// Footpad in world units; a loose shape with no height counts as 1 high (getWorldSize).
	int worldX() const { return xSize * 32; }
	int worldY() const { return ySize * 32; }
	int worldZ() const { return zSize == 0 && !fixed ? 1 : zSize * 8; }
};

// One frame, drawn to an image. The hot spot (xoff, yoff) is where the item's screen position
// lands; a flipped item mirrors the frame about it (SKIPDRAW.ASM, FLIPSKIP.ASM).
struct Frame
{
	int width = 0;
	int height = 0;
	int xoff = 0;
	int yoff = 0;
	QImage image;		// ARGB32 premultiplied, transparent where the frame skips
	QImage flipped;
	std::vector<uint8_t> pixels;	// palette indices, 0xff... see opaque
	std::vector<uint8_t> opaque;	// 1 where the frame draws
	bool packed = true;	// its file has runs of one colour as such; the letters of a font have not

	// The frame's rectangle with its hot spot at (0, 0).
	int left(bool flip) const { return flip ? -(width - 1 - xoff) : -xoff; }
	int top() const { return -yoff; }
	bool hit(int dx, int dy, bool flip) const;
};

class Palette
{
public:
	bool load(const QString &path, QString *error);
	bool setData(const QByteArray &file);
	QRgb color(int index) const { return colors_[index & 0xff]; }

private:
	QRgb colors_[256] = {};
};

class Shapes
{
public:
	bool load(const QString &staticDir, QString *error);
	int count() const { return flex_.count(); }
	int frameCount(int shape) const;
	QByteArray record(int shape) const { return flex_.record(shape); }
	// The frame, decoded the first time it is asked for; null when there is none. Thread safe.
	const Frame *frame(int shape, int frame) const;
	// Every frame of the shape, decoded (a missing one is empty).
	QVector<Frame> frames(int shape) const;
	// Puts these frames in place of the shape's (Sprites::encodeShape); false, with error, when they
	// cannot be written. Frames handed out before stay valid until the shapes are loaded again.
	bool setFrames(int shape, const QVector<Frame> &frames, QString *error);
	// Puts these records, as another U8SHAPES.FLX has them, in place of the shapes'; an empty one: no shape.
	bool setRecords(const QMap<int, QByteArray> &records);
	// U8SHAPES.FLX as it should be written.
	const QByteArray &shapeFile() const { return flex_.bytes(); }
	const TypeInfo &type(int shape) const;
	// Changes a shape's type flags; typeFile() then holds TYPEFLAG.DAT as it should be written.
	void setType(int shape, const TypeInfo &type);
	const QByteArray &typeFile() const { return typeFile_; }
	const Palette &palette() const { return palette_; }
	// The colours of another U8PAL.PAL: every frame is drawn again with them.
	bool setPalette(const QByteArray &file);
	// A frame of any record like a shape's: the interface's pictures, a font, the mouse pointer.
	static Frame decode(const char *record, int size, int frame, const Palette &palette);

private:

	Flex flex_;
	Palette palette_;
	std::vector<TypeInfo> types_;
	QByteArray typeFile_;
	mutable QMutex lock_;
	mutable std::vector<std::vector<std::unique_ptr<Frame>>> frames_;
	mutable std::vector<bool> tried_;
	std::vector<std::unique_ptr<Frame>> replaced_;	// frames of shapes changed since, still pointed at
};
