#include "data/film.h"

#include <QObject>

#include <algorithm>

namespace
{

enum { PaletteRecord = 1, PictureRecord = 2, SpeechRecord = 13, TextRecord = 17, PaletteBytes = 0x300 };
enum { MostMs = 60 * 60 * 1000 };	// a film that goes round for ever is cut here

int word(const QByteArray &b, int at)
{
	return at + 2 <= b.size() ? int16_t(read16(b.constData() + at)) : 0;
}

}

bool Film::load(const QByteArray &file, QString *error)
{
	*this = Film();
	if (!flex_.setData(file, QObject::tr("The film"), error))
		return false;
	const QByteArray events = flex_.count() > 1 ? flex_.record(0) : QByteArray();
	if (events.size() < 6)
	{
		*error = QObject::tr("It has no list of what happens in it.");
		return false;
	}
	run();
	at(0);
	return true;
}

// FlicPlayer::interruptHandler: each tick either does the events of the picture that is next and reads one
// record, or draws the picture read. The times are the ticks'; a fade goes on by itself meanwhile.
void Film::run()
{
	const QByteArray events = flex_.record(0);
	const int count = int(events.size()) / 6;
	double ms = 0, tick = 1000.0 / 10;
	int next = 0, record = 1, frame = 0, loops = -1;
	auto tell = [&](FilmMoment::What what, int value = 0) { moments_.append({int(ms + 0.5), what, value, frame}); };
	auto field = [&](int event, int k) { return event < count ? word(events, event * 6 + k * 2) : -1; };
	while (record < flex_.count() && ms < MostMs)
	{
		ms += tick;
		if (field(next, 0) == -1)
			break;
		bool again = false;	// this tick ends with the event
		while (!again && next < count && field(next, 0) == frame)
		{
			const int value = field(next, 2);
			switch (field(next, 1))
			{
			case 3: tell(FilmMoment::Music, value); break;
			case 4: tell(FilmMoment::StopMusic); break;
			case 5: tell(FilmMoment::Sound, value); break;
			case 6: tell(FilmMoment::StopSound, value); break;
			case 7:
				if (value + 3 > 0)
				{
					tick = 1000.0 / (value + 3);
					tell(FilmMoment::Speed, value + 3);
				}
				break;
			case 8: tell(FilmMoment::FadeOut); again = true; break;
			case 9: tell(FilmMoment::FadeIn); again = true; break;
			case 11:
				if (loops < 0)
				{
					loops = field(next++, 0) - 1;
					record = value;
				}
				else if (loops-- > 0)
					record = value;
				break;
			case 12:
			{
				const double wait = (std::max(0, value) + 1) * 1000.0 / 15;
				tell(FilmMoment::Wait, int(wait));
				ms += wait;
				again = true;
				break;
			}
			case 14: tell(FilmMoment::Say, value); break;
			case 15: tell(FilmMoment::Flash); break;
			case 16: tell(FilmMoment::Unflash); break;
			case 18: tell(FilmMoment::ClearText); break;
			default: break;
			}
			next++;
		}
		if (again)
			continue;
		if (record < 1 || record >= flex_.count())
			break;
		if (flex_.size(record) > 2)
		{
			const int type = word(flex_.record(record), 0);
			if (type == PaletteRecord && flex_.size(record) >= 2 + PaletteBytes)
				tell(FilmMoment::Palette, record);
			else if (type == PictureRecord)
			{
				ms += tick;
				tell(FilmMoment::Picture, record);
				frame++;
			}
		}
		record++;
	}
	pictures_ = frame;
	tell(FilmMoment::End);
}

// SkipDraw (u8/skipdraw.asm) on a screen of its own, looking at every offset: rows of (transparent pixels,
// pixels that follow) pairs; in a compressed picture the second is twice the count, and one more when a
// single colour is repeated.
void Film::draw(int record)
{
	const QByteArray r = flex_.record(record).mid(2);
	const bool packed = word(r, 0) & 1;
	const int width = word(r, 2), height = word(r, 4), left = -word(r, 6), top = -word(r, 8);
	const auto *b = reinterpret_cast<const uint8_t *>(r.constData());
	const int size = int(r.size());
	auto put = [&](int x, int y, uint8_t c) {
		if (x >= 0 && x < Width && y >= 0 && y < Height)
			screen_[y * Width + x] = char(c);
	};
	for (int row = 0; row < height && 10 + row * 2 + 2 <= size; row++)
	{
		int at = 10 + row * 2;
		at += read16(r.constData() + at);
		for (int x = 0; x < width && at < size;)
		{
			x += b[at++];
			if (x >= width || at >= size)
				break;
			int n = b[at++];
			const bool fill = packed && (n & 1);
			if (packed)
				n >>= 1;
			for (int k = 0; k < n && at < size; k++)
				put(left + x + k, top + row, b[fill ? at : at++]);
			if (fill)
				at++;
			x += n;
		}
	}
}

QImage Film::at(int ms)
{
	if (screen_.isEmpty() || (done_ > 0 && moments_[done_ - 1].ms > ms))
	{
		done_ = 0;
		screen_ = QByteArray(Width * Height, 0);
		palette_ = QByteArray(PaletteBytes, 0);
		palettes_ = false;
		fadeFrom_ = fadeTo_ = -64;
		fadeAt_ = 0;
	}
	auto level = [&](int when) { return fadeFrom_ + (fadeTo_ - fadeFrom_) * std::clamp(when - fadeAt_, 0, int(FadeMs)) / FadeMs; };
	auto fade = [&](int when, int to) {
		fadeFrom_ = level(when);
		fadeTo_ = to;
		fadeAt_ = when;
	};
	for (; done_ < moments_.size() && moments_[done_].ms <= ms; done_++)
	{
		const FilmMoment &m = moments_[done_];
		switch (m.what)
		{
		case FilmMoment::Picture: draw(m.value); break;
		case FilmMoment::Palette:
			// The game compares with a palette it never fills in, so any but the first clears the screen.
			if (palettes_)
				screen_.fill(0);
			palettes_ = true;
			palette_ = flex_.record(m.value).mid(2, PaletteBytes);
			break;
		case FilmMoment::FadeOut: fade(m.ms, -64); break;
		case FilmMoment::Flash: fade(m.ms, 64); break;
		case FilmMoment::FadeIn:
		case FilmMoment::Unflash: fade(m.ms, 0); break;
		default: break;
		}
	}
	const int f = level(ms);
	QImage out(reinterpret_cast<const uchar *>(screen_.constData()), Width, Height, Width, QImage::Format_Indexed8);
	out = out.copy();
	QVector<QRgb> colours(256);
	for (int c = 0; c < 256; c++)
	{
		int v[3];
		for (int k = 0; k < 3; k++)
		{
			const int full = (uint8_t(palette_[c * 3 + k]) & 63) * 255 / 63;
			v[k] = f < 0 ? full * (64 + f) / 64 : full + (255 - full) * f / 64;
		}
		colours[c] = qRgb(v[0], v[1], v[2]);
	}
	out.setColorTable(colours);
	return out;
}

QByteArray Film::words(int record) const
{
	const QByteArray r = record > 0 && record <= flex_.count() ? flex_.record(record - 1) : QByteArray();
	return r.size() > 6 && word(r, 0) == TextRecord ? QByteArray(r.constData() + 6, int(qstrnlen(r.constData() + 6, uint(r.size() - 6)))) : QByteArray();
}

QByteArray Film::speech(int record, int *rate) const
{
	const QByteArray r = record >= 0 && record < flex_.count() ? flex_.record(record) : QByteArray();
	// After the type: how many samples, how many a second, and a header's worth of nothing else.
	enum { Start = 2 + 32 };
	if (r.size() <= Start || word(r, 0) != SpeechRecord)
		return QByteArray();
	QByteArray out = r.mid(Start, int(std::min<uint32_t>(read32(r.constData() + 2), uint32_t(r.size()))));
	for (char &c : out)
		c = char(c ^ 0x80);	// signed there
	if (rate)
		*rate = std::max<int>(1000, read16(r.constData() + 6));
	return out;
}

QByteArray Film::caption(int ms) const
{
	QByteArray out;
	for (const FilmMoment &m : moments_)
	{
		if (m.ms > ms)
			break;
		if (m.what == FilmMoment::ClearText)
			out.clear();
		else if (m.what == FilmMoment::Say && !words(m.value).isEmpty())
			out = words(m.value);
	}
	return out;
}

static void put16(QByteArray *b, int v)
{
	b->append(char(v & 0xff)).append(char(v >> 8 & 0xff));
}

QByteArray Film::nothing(const QByteArray &original)
{
	QByteArray end;
	for (int v : {-1, 0, 0})
		put16(&end, v);
	return buildFlex(original, {end, QByteArray(2, 0), QByteArray(2, 0)}, false);
}

// SkipDraw's picture, the screen's size: every row its runs of one colour and of others.
static QByteArray picture(const QImage &image)
{
	QByteArray out, rows;
	for (int v : {2, 1, int(Film::Width), int(Film::Height), 0, 0})
		put16(&out, v);
	for (int y = 0; y < Film::Height; y++)
	{
		const uchar *p = image.constScanLine(y);
		put16(&out, 2 * (Film::Height - y) + int(rows.size()));
		for (int x = 0; x < Film::Width;)
		{
			auto same = [&](int from) {
				int n = 1;
				while (from + n < Film::Width && n < 127 && p[from + n] == p[from])
					n++;
				return n;
			};
			rows.append('\0');
			if (const int n = same(x); n > 3)
			{
				rows.append(char(n << 1 | 1)).append(char(p[x]));
				x += n;
				continue;
			}
			int n = 1;
			while (x + n < Film::Width && n < 127 && same(x + n) <= 3)
				n++;
			rows.append(char(n << 1)).append(reinterpret_cast<const char *>(p + x), n);
			x += n;
		}
	}
	return out + rows;
}

QByteArray Film::slides(const QByteArray &original, const QVector<QImage> &pictures, int seconds, int tune, QString *error)
{
	enum { FadeOutEvent = 8, FadeInEvent = 9, WaitEvent = 12, MusicEvent = 3, StopMusicEvent = 4, WaitsASecond = 15 };
	if (pictures.isEmpty() || pictures.size() > MostPictures)
	{
		*error = QObject::tr("A film can have 1 to %1 pictures.").arg(int(MostPictures));
		return QByteArray();
	}
	QByteArray events;
	auto event = [&](int frame, int what, int value) {
		for (int v : {frame, what, value})
			put16(&events, v);
	};
	QVector<QByteArray> records{QByteArray()};
	if (tune > 0)
		event(0, MusicEvent, tune);
	event(0, FadeOutEvent, 0);
	for (int i = 0; i < pictures.size(); i++)
	{
		QImage screen(Width, Height, QImage::Format_RGB32);
		screen.fill(Qt::black);
		const QImage fit = pictures[i].convertToFormat(QImage::Format_RGB32).scaled(Width, Height, Qt::KeepAspectRatio, Qt::SmoothTransformation);
		const int left = (Width - fit.width()) / 2, top = (Height - fit.height()) / 2;
		for (int y = 0; y < fit.height(); y++)
			for (int x = 0; x < fit.width(); x++)
				screen.setPixel(left + x, top + y, fit.pixel(x, y));
		// Colour 0 is black: a new palette clears the screen to it.
		const QImage few = screen.convertToFormat(QImage::Format_Indexed8, Qt::DiffuseDither);
		QVector<QRgb> colours = few.colorTable();
		QImage image = few.copy();
		if (colours.size() > 255)
		{
			// Room for it: the two nearest colours become one.
			int a = 0, b = 1, best = INT_MAX;
			for (int i = 0; i < colours.size(); i++)
				for (int j = i + 1; j < colours.size(); j++)
				{
					const int r = qRed(colours[i]) - qRed(colours[j]), g = qGreen(colours[i]) - qGreen(colours[j]), l = qBlue(colours[i]) - qBlue(colours[j]);
					if (const int d = r * r + g * g + l * l; d < best)
						best = d, a = i, b = j;
				}
			for (int y = 0; y < Height; y++)
				for (uchar *p = image.scanLine(y), *end = p + Width; p < end; p++)
					*p = uchar(*p == b ? a : *p > b ? *p - 1 : *p);
			colours.remove(b);
		}
		for (int y = 0; y < Height; y++)
			for (uchar *p = image.scanLine(y), *end = p + Width; p < end; p++)
				++*p;
		QByteArray palette;
		put16(&palette, PaletteRecord);
		palette.append(3, '\0');
		for (QRgb c : colours)
			for (int v : {qRed(c), qGreen(c), qBlue(c)})
				palette.append(char((v * 63 + 127) / 255));
		palette.append(2 + PaletteBytes - palette.size(), '\0');
		records << palette << picture(image);
		event(i + 1, FadeInEvent, 0);
		event(i + 1, WaitEvent, std::clamp(seconds, 1, 600) * WaitsASecond);
		event(i + 1, FadeOutEvent, 0);
		event(i + 1, WaitEvent, WaitsASecond + 3);
	}
	if (tune > 0)
		event(int(pictures.size()), StopMusicEvent, 0);
	event(-1, 0, 0);
	records[0] = events;
	// The film ends at once when the last record is read: these leave time for the events after the last picture.
	records << QByteArray(2, 0) << QByteArray(2, 0);
	return buildFlex(original, records, false);
}
