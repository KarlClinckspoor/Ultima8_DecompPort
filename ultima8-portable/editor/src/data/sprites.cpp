#include "data/sprites.h"

#include <QHash>
#include <QObject>

#include <algorithm>
#include <climits>

namespace Sprites
{

void makeImages(Frame &f, const Palette &palette)
{
	f.image = QImage(std::max(1, f.width), std::max(1, f.height), QImage::Format_ARGB32_Premultiplied);
	f.image.fill(0);
	for (int row = 0; row < f.height; row++)
	{
		QRgb *line = reinterpret_cast<QRgb *>(f.image.scanLine(row));
		for (int x = 0; x < f.width; x++)
		{
			const size_t at = size_t(row) * f.width + x;
			line[x] = f.opaque[at] ? palette.color(f.pixels[at]) : 0;
		}
	}
	f.flipped = f.image.mirrored(true, false);
}

Frame fromImage(const QImage &source, int xoff, int yoff, const Palette &palette, int *offPalette)
{
	const QImage image = source.convertToFormat(QImage::Format_ARGB32);
	Frame f;
	f.width = image.width();
	f.height = image.height();
	f.xoff = xoff;
	f.yoff = yoff;
	f.pixels.assign(size_t(f.width) * f.height, 0);
	f.opaque.assign(size_t(f.width) * f.height, 0);
	QHash<QRgb, int> nearest;
	int far = 0;
	for (int y = 0; y < f.height; y++)
	{
		const QRgb *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
		for (int x = 0; x < f.width; x++)
		{
			const QRgb c = line[x];
			if (qAlpha(c) < 128)
				continue;
			const QRgb key = c | 0xff000000;
			auto it = nearest.constFind(key);
			int best = 0;
			if (it != nearest.constEnd())
				best = *it;
			else
			{
				int bestDistance = INT_MAX;
				for (int i = 0; i < 256; i++)
				{
					const QRgb p = palette.color(i);
					const int dr = qRed(p) - qRed(c), dg = qGreen(p) - qGreen(c), db = qBlue(p) - qBlue(c);
					const int d = 2 * dr * dr + 4 * dg * dg + 3 * db * db;
					if (d < bestDistance)
					{
						bestDistance = d;
						best = i;
					}
				}
				// More than about 24 levels away on each channel.
				nearest.insert(key, bestDistance > 9 * 24 * 24 ? best | 0x100 : best);
				best = nearest.value(key);
			}
			if (best & 0x100)
				far++;
			const size_t at = size_t(y) * f.width + x;
			f.pixels[at] = uint8_t(best & 0xff);
			f.opaque[at] = 1;
		}
	}
	if (offPalette)
		*offPalette = far;
	makeImages(f, palette);
	return f;
}

Frame blank(int width, int height, const Palette &palette)
{
	Frame f;
	f.width = width;
	f.height = height;
	f.xoff = width / 2;
	f.yoff = height - 1;
	f.pixels.assign(size_t(width) * height, 0);
	f.opaque.assign(size_t(width) * height, 0);
	makeImages(f, palette);
	return f;
}

// One frame's rows, uncompressed: for each row, skip and run pairs (each at most 255, no run of
// no pixels) adding up to the width.
static QByteArray encodeRows(const Frame &f, QVector<int> &rowStarts)
{
	QByteArray data;
	for (int y = 0; y < f.height; y++)
	{
		rowStarts << data.size();
		int x = 0;
		while (x < f.width)
		{
			int skip = 0;
			while (x + skip < f.width && !f.opaque[size_t(y) * f.width + x + skip])
				skip++;
			// A gap that runs to the end of the row ends it.
			if (x + skip == f.width)
			{
				data.append(char(skip));
				break;
			}
			int run = 0;
			while (x + skip + run < f.width && f.opaque[size_t(y) * f.width + x + skip + run] && run < 255)
				run++;
			data.append(char(skip));
			data.append(char(run));
			for (int i = 0; i < run; i++)
				data.append(char(f.pixels[size_t(y) * f.width + x + skip + i]));
			x += skip + run;
		}
	}
	return data;
}

static QByteArray encodeFrame(int shape, int frame, const Frame &f)
{
	QByteArray out(8, '\0');
	out[0] = char(shape & 0xff);
	out[1] = char(shape >> 8);
	out[2] = char(frame & 0xff);
	out[3] = char(frame >> 8);
	auto put16 = [&](int v) {
		out.append(char(v & 0xff));
		out.append(char((v >> 8) & 0xff));
	};
	put16(0);	// not compressed
	put16(f.width);
	put16(f.height);
	put16(f.xoff);
	put16(f.yoff);
	QVector<int> rowStarts;
	const QByteArray rows = encodeRows(f, rowStarts);
	// Each row's offset is from the offset's own place to its data, which follows the table.
	const int table = out.size();
	for (int y = 0; y < f.height; y++)
		put16(f.height * 2 - y * 2 + rowStarts[y]);
	Q_ASSERT(out.size() == table + f.height * 2);
	out.append(rows);
	return out;
}

Check check(const Frame &f, const TypeInfo &t)
{
	Check c;
	if (f.width < 1 || f.height < 1)
		c.errors << QObject::tr("It has no pixels: a frame must be at least 1 x 1.");
	if (f.width > MaxWidth)
		c.errors << QObject::tr("It is %1 pixels wide; at most %2 can be written (a longer transparent gap would "
			"need a run of no pixels, which the game draws as 65536).").arg(f.width).arg(MaxWidth);
	if (f.height > MaxHeight)
		c.errors << QObject::tr("It is %1 pixels high; at most %2 (the screen is 200).").arg(f.height).arg(MaxHeight);
	if (!c.errors.isEmpty())
		return c;
	if (encodeFrame(0, 0, f).size() > MaxFrameBytes)
		c.errors << QObject::tr("It takes more than %1 bytes; the game's sizes are 16-bit.").arg(MaxFrameBytes);
	if (f.height > 200)
		c.warnings << QObject::tr("It is taller than the screen (%1 pixels).").arg(f.height);
	bool any = false;
	for (uint8_t o : f.opaque)
		any |= o != 0;
	if (!any)
		c.warnings << QObject::tr("Every pixel is transparent.");
	// Hot spots just outside the picture are common (the box's near corner below a round barrel);
	// one far away draws the item away from where it stands.
	if (f.xoff < -64 || f.xoff >= f.width + 64 || f.yoff < -64 || f.yoff >= f.height + 64)
		c.warnings << QObject::tr("The hot spot (%1, %2) is far outside the picture; the item is drawn away from where it "
			"stands.").arg(f.xoff).arg(f.yoff);
	// The box the game sorts by, on screen: x reaches xd left and xd/2 up from the hot spot, y
	// yd right and yd/2 up, and the height zd up. A picture well outside it is drawn in the wrong
	// order against its neighbours.
	const int xd = t.xSize * 8, yd = t.ySize * 8, zd = t.zSize * 8;
	const QRect box(-xd, -xd / 2 - yd / 2 - zd, xd + yd + 1, xd / 2 + yd / 2 + zd + 1);
	const QRect picture(-f.xoff, -f.yoff, f.width, f.height);
	if (xd + yd > 0 && !box.adjusted(-16, -16, 16, 16).contains(picture))
		c.warnings << QObject::tr("The picture reaches well outside the shape's box (%1 x %2 x %3 world units); "
			"it may be drawn over or under its neighbours in the wrong order. Shape Properties sets the box.")
			.arg(t.xSize * 32).arg(t.ySize * 32).arg(t.zSize * 8);
	if (t.trans)
	{
		bool blends = false;
		for (size_t i = 0; i < f.pixels.size(); i++)
			blends |= f.opaque[i] && f.pixels[i] >= 8 && f.pixels[i] <= 14;
		if (!blends)
			c.warnings << QObject::tr("The shape is translucent, but only palette colours 8 to 14 blend, and the "
				"picture uses none of them.");
	}
	return c;
}

Check checkShape(int shape, const QVector<Frame> &frames, const TypeInfo &t)
{
	Check c;
	if (shape <= 0 || shape >= 2048)
		c.errors << QObject::tr("Shape %1: the game has shapes 1 to 2047.").arg(shape);
	if (frames.isEmpty())
		c.errors << QObject::tr("A shape needs at least one frame.");
	if (frames.size() > MaxFrames)
		c.errors << QObject::tr("%1 frames; the game's frame table holds at most %2.").arg(frames.size()).arg(int(MaxFrames));
	else if (frames.size() > ItemFrames)
		c.warnings << QObject::tr("%1 frames: an item can only show frames 0 to %2 (its frame is a byte); only NPCs' "
			"animations use more.").arg(frames.size()).arg(ItemFrames - 1);
	if (shape > LastSafe && shape < 2048)
		c.warnings << QObject::tr("Shape %1 is above %2: its usecode class number is also an NPC's (1024 + npc) or an "
			"egg's (1151 + quality). Shapes %3 to %2 are free.").arg(shape).arg(LastSafe).arg(int(FirstFree));
	for (int i = 0; i < frames.size(); i++)
	{
		const Check one = check(frames[i], t);
		for (const QString &e : one.errors)
			c.errors << QObject::tr("Frame %1: %2").arg(i).arg(e);
		for (const QString &w : one.warnings)
			c.warnings << QObject::tr("Frame %1: %2").arg(i).arg(w);
	}
	return c;
}

QByteArray encodeShape(int shape, const QVector<Frame> &frames, QString *error)
{
	QStringList problems;
	if (frames.isEmpty())
		problems << QObject::tr("A shape needs at least one frame.");
	if (frames.size() > MaxFrames)
		problems << QObject::tr("At most %1 frames.").arg(int(MaxFrames));
	for (int i = 0; i < frames.size() && problems.isEmpty(); i++)
	{
		const Frame &f = frames[i];
		if (f.width < 1 || f.height < 1 || f.width > MaxWidth || f.height > MaxHeight)
			problems << QObject::tr("Frame %1 is %2 x %3; frames must be 1 x 1 to %4 x %5.").arg(i).arg(f.width)
				.arg(f.height).arg(int(MaxWidth)).arg(int(MaxHeight));
	}
	QVector<QByteArray> encoded;
	for (int i = 0; i < frames.size() && problems.isEmpty(); i++)
	{
		encoded << encodeFrame(shape, i, frames[i]);
		if (encoded.last().size() > MaxFrameBytes)
			problems << QObject::tr("Frame %1 takes more than %2 bytes.").arg(i).arg(int(MaxFrameBytes));
	}
	if (!problems.isEmpty())
	{
		if (error)
			*error = problems.join(QLatin1Char(' '));
		return {};
	}
	int maxWidth = 0, maxHeight = 0;
	for (const Frame &f : frames)
	{
		maxWidth = std::max(maxWidth, f.width);
		maxHeight = std::max(maxHeight, f.height);
	}
	QByteArray out;
	auto put16 = [&](int v) {
		out.append(char(v & 0xff));
		out.append(char((v >> 8) & 0xff));
	};
	put16(maxWidth);
	put16(maxHeight);
	put16(int(frames.size()));
	int at = 6 + int(frames.size()) * 6;
	for (const QByteArray &e : encoded)
	{
		out.append(char(at & 0xff));
		out.append(char((at >> 8) & 0xff));
		out.append(char((at >> 16) & 0xff));
		out.append(char(0x80));	// on disk, as the shipped files have it
		put16(int(e.size()));
		at += int(e.size());
	}
	for (const QByteArray &e : encoded)
		out.append(e);
	return out;
}

}
