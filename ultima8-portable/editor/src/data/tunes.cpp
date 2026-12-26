#include "data/tunes.h"

#include <QHash>
#include <QObject>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <vector>

static bool fail(QString *error, const QString &why)
{
	if (error)
		*error = why;
	return false;
}

static quint32 big(const QByteArray &d, qsizetype at, int bytes)
{
	quint32 v = 0;
	for (int i = 0; i < bytes; i++)
		v = v << 8 | uint8_t(at + i < d.size() ? d[at + i] : 0);
	return v;
}

static void putBig(QByteArray *d, quint32 v, int bytes)
{
	for (int i = bytes - 1; i >= 0; i--)
		d->append(char(v >> (8 * i)));
}

// A number in sevens of bits, the high ones first. False at the end of the data.
static bool readNumber(const QByteArray &d, qsizetype *at, int *out)
{
	int v = 0;
	for (int n = 0; n < 4; n++)
	{
		if (*at >= d.size())
			return false;
		const uint8_t b = uint8_t(d[(*at)++]);
		v = v << 7 | (b & 0x7f);
		if (!(b & 0x80))
		{
			*out = v;
			return true;
		}
	}
	return false;
}

static QByteArray number(int v)
{
	QByteArray out(1, char(v & 0x7f));
	while (v >>= 7)
		out.prepend(char(0x80 | (v & 0x7f)));
	return out;
}

// The event with this status, its data taken with it.
static bool readEvent(const QByteArray &d, qsizetype *at, uint8_t status, QByteArray *out)
{
	*out = QByteArray(1, char(status));
	int size = 0;
	if (status == 0xff || status == 0xf0 || status == 0xf7)
	{
		if (status == 0xff)
		{
			if (*at >= d.size())
				return false;
			out->append(d[(*at)++]);
		}
		const qsizetype from = *at;
		if (!readNumber(d, at, &size))
			return false;
		out->append(d.mid(from, *at - from));
	}
	else
		size = (status & 0xf0) == 0xc0 || (status & 0xf0) == 0xd0 ? 1 : 2;
	if (*at + size > d.size())
		return false;
	out->append(d.mid(*at, size));
	*at += size;
	return true;
}

static bool isEnd(const QByteArray &e) { return e.size() >= 2 && uint8_t(e[0]) == 0xff && e[1] == 0x2f; }
static bool isTempo(const QByteArray &e) { return e.size() >= 6 && uint8_t(e[0]) == 0xff && e[1] == 0x51; }

// At one time, what sets up the channels comes before the notes.
static void inOrder(QVector<Tunes::Event> *events)
{
	std::stable_sort(events->begin(), events->end(), [](const Tunes::Event &a, const Tunes::Event &b) {
		if (a.at != b.at)
			return a.at < b.at;
		const int x = isEnd(a.bytes) ? 2 : a.note(), y = isEnd(b.bytes) ? 2 : b.note();
		return x < y; });
}

bool Tunes::readXmi(const QByteArray &record, QVector<Event> *out, QString *error)
{
	out->clear();
	// The first FORM XMID, wherever it is; then its EVNT.
	const qsizetype form = record.indexOf("XMID", record.indexOf("CAT ") >= 0 ? record.indexOf("CAT ") + 12 : 0);
	if (!record.startsWith("FORM") || form < 0)
		return fail(error, QObject::tr("This is not a tune (XMIDI)."));
	QByteArray d;
	for (qsizetype at = form + 4; at + 8 <= record.size();)
	{
		const qsizetype size = big(record, at + 4, 4);
		if (record.mid(at, 4) == "EVNT")
		{
			d = record.mid(at + 8, size);
			break;
		}
		at += 8 + size + (size & 1);
	}
	if (d.isEmpty())
		return fail(error, QObject::tr("The tune has no notes."));
	int time = 0;
	for (qsizetype at = 0; at < d.size();)
	{
		const uint8_t b = uint8_t(d[at]);
		if (b < 0x80)
		{
			time += b;
			at++;
			continue;
		}
		at++;
		Event e;
		e.at = time;
		if (!readEvent(d, &at, b, &e.bytes) || (e.note() && !readNumber(d, &at, &e.length)))
			return fail(error, QObject::tr("The tune is cut short."));
		*out << e;
		if (isEnd(e.bytes))
			break;
	}
	return true;
}

QByteArray Tunes::writeXmi(const QVector<Event> &given)
{
	QVector<Event> events = given;
	std::stable_sort(events.begin(), events.end(), [](const Event &a, const Event &b) { return a.at < b.at; });
	QByteArray notes, timbres;
	QSet<int> had;
	int bank[16] = {}, count = 0;
	auto timbre = [&](int patch, int in) {
		if (had.contains(in << 8 | patch))
			return;
		had.insert(in << 8 | patch);
		timbres.append(char(patch));
		timbres.append(char(in));
		count++;
	};
	int time = 0;
	bool ended = false;
	for (const Event &e : events)
	{
		if (ended)
			break;
		for (int wait = e.at - time; wait > 0; wait -= 0x7f)
			notes.append(char(std::min(wait, 0x7f)));
		time = std::max(time, e.at);
		notes += e.bytes;
		if (e.note())
			notes += number(e.length);
		const int status = uint8_t(e.bytes[0]), channel = status & 15;
		if ((status & 0xf0) == 0xb0 && e.bytes[1] == 114)
			bank[channel] = uint8_t(e.bytes[2]);
		else if ((status & 0xf0) == 0xc0 && channel != 9)
			timbre(uint8_t(e.bytes[1]), bank[channel]);
		else if (e.note() && channel == 9)
			timbre(uint8_t(e.bytes[1]), 127);	// a drum
		ended = isEnd(e.bytes);
	}
	if (!ended)
		notes += QByteArray("\xff\x2f\x00", 3);
	auto chunk = [](const char *name, QByteArray data) {
		QByteArray c(name, 4);
		putBig(&c, quint32(data.size()), 4);
		if (data.size() & 1)
			data.append('\0');
		return c + data;
	};
	timbres.prepend(char(count >> 8)).prepend(char(count & 0xff));
	const QByteArray tune = QByteArray("XMID") + (count ? chunk("TIMB", timbres) : QByteArray()) + chunk("EVNT", notes);
	return chunk("FORM", QByteArray("XDIR") + chunk("INFO", QByteArray("\x01\x00", 2))) + chunk("CAT ", QByteArray("XMID") + chunk("FORM", tune));
}

bool Tunes::readMidi(const QByteArray &file, QVector<Event> *out, QString *error)
{
	out->clear();
	if (file.startsWith("RIFF") && file.mid(8, 4) == "RMID")
		return readMidi(file.mid(20), out, error);
	if (!file.startsWith("MThd") || file.size() < 14)
		return fail(error, QObject::tr("This is not a MIDI file."));
	const int format = int(big(file, 8, 2)), tracks = int(big(file, 10, 2)), division = int(big(file, 12, 2));
	if (format > 1)
		return fail(error, QObject::tr("This MIDI file holds several pieces of music (format 2): save it as format 0 or 1."));
	if (division == 0)
		return fail(error, QObject::tr("The MIDI file is damaged."));
	struct Raw { qint64 at; QByteArray bytes; };
	QVector<Raw> all;
	qsizetype at = 8 + big(file, 4, 4);
	for (int t = 0; t < tracks && at + 8 <= file.size(); t++)
	{
		const qsizetype size = big(file, at + 4, 4);
		const QByteArray d = file.mid(at + 8, size);
		const bool track = file.mid(at, 4) == "MTrk";
		at += 8 + size;
		if (!track)
		{
			t--;
			continue;
		}
		qint64 time = 0;
		uint8_t running = 0;
		for (qsizetype p = 0; p < d.size();)
		{
			int wait = 0;
			Raw e;
			if (!readNumber(d, &p, &wait) || p >= d.size())
				break;
			time += wait;
			uint8_t status = uint8_t(d[p]);
			if (status & 0x80)
				p++;
			else
				status = running;
			if (!(status & 0x80))
				return fail(error, QObject::tr("The MIDI file is damaged."));
			if (status < 0xf0)
				running = status;
			e.at = time;
			if (!readEvent(d, &p, status, &e.bytes))
				return fail(error, QObject::tr("The MIDI file is cut short."));
			if (isEnd(e.bytes))
				break;
			all << e;
		}
	}
	std::stable_sort(all.begin(), all.end(), [](const Raw &a, const Raw &b) { return a.at < b.at; });
	// Ticks of the file to ticks of the game, through its changes of tempo.
	double now = 0, perTick = (division & 0x8000) ? double(TicksASecond) / (-int(int8_t(division >> 8)) * (division & 0xff))
		: 0.5 * TicksASecond / division;
	qint64 before = 0;
	QHash<int, QVector<int>> sounding;	// by channel and note: the notes not ended yet
	for (const Raw &r : all)
	{
		now += double(r.at - before) * perTick;
		before = r.at;
		const int tick = int(now + 0.5), status = uint8_t(r.bytes[0]);
		if (isTempo(r.bytes))
		{
			if (!(division & 0x8000))
				perTick = big(r.bytes, 3, 3) * 1e-6 * TicksASecond / division;
			*out << Event{tick, r.bytes, 0};	// for the bars
			continue;
		}
		if (status == 0xff && r.bytes[1] == 0x58)
		{
			*out << Event{tick, r.bytes, 0};
			continue;
		}
		if (status == 0xff || status == 0xf7)
			continue;	// words and marks: the game has no use for them
		const int kind = status & 0xf0, key = (status & 15) << 8 | (r.bytes.size() > 1 ? uint8_t(r.bytes[1]) : 0);
		if (kind == 0x80 || (kind == 0x90 && r.bytes[2] == 0))
		{
			if (!sounding[key].isEmpty())
			{
				Event &e = (*out)[sounding[key].takeFirst()];
				e.length = tick - e.at;
			}
			continue;
		}
		if (kind == 0x90)
			sounding[key] << int(out->size());
		*out << Event{tick, r.bytes, 0};
	}
	const int last = int(now + 0.5);
	for (const auto &notes : sounding)
		for (int i : notes)
			(*out)[i].length = last - (*out)[i].at;
	bool any = false;
	for (const Event &e : *out)
		any = any || e.note();
	if (!any)
		return fail(error, QObject::tr("There are no notes in the file."));
	*out << Event{last, QByteArray("\xff\x2f\x00", 3), 0};
	inOrder(out);
	return true;
}

QByteArray Tunes::writeMidi(const QVector<Event> &events)
{
	enum { Division = 960 };
	struct Raw { int at, order; QByteArray bytes; };
	QVector<Raw> all;
	int last = 0;
	for (const Event &e : events)
	{
		last = std::max(last, e.at + e.length);
		if (isEnd(e.bytes))
			continue;
		all << Raw{e.at, e.note() ? 2 : 1, e.bytes};
		if (e.note())	// one of no length ends after it begins
			all << Raw{e.at + e.length, e.length ? 0 : 3, QByteArray(1, char(0x80 | (e.bytes[0] & 15))) + e.bytes[1] + char(0x40)};
	}
	std::stable_sort(all.begin(), all.end(), [](const Raw &a, const Raw &b) { return a.at != b.at ? a.at < b.at : a.order < b.order; });
	// The file's ticks go by the tempo, the game's do not.
	QByteArray track;
	double perTick = double(Division) / (0.5 * TicksASecond), now = 0;
	qint64 written = 0;
	int time = 0;
	auto to = [&](int at) {
		now += (at - time) * perTick;
		time = at;
		const qint64 tick = qint64(now + 0.5);
		track += number(int(tick - written));
		written = tick;
	};
	for (const Raw &r : all)
	{
		to(r.at);
		track += r.bytes;
		if (isTempo(r.bytes) && big(r.bytes, 3, 3))
			perTick = double(Division) / (big(r.bytes, 3, 3) * 1e-6 * TicksASecond);
	}
	to(last);
	track += QByteArray("\xff\x2f\x00", 3);
	QByteArray out("MThd");
	putBig(&out, 6, 4);
	putBig(&out, 0, 2);
	putBig(&out, 1, 2);
	putBig(&out, Division, 2);
	out += "MTrk";
	putBig(&out, quint32(track.size()), 4);
	return out + track;
}

int Tunes::withoutMissingDrums(QVector<Event> *events)
{
	const qsizetype before = events->size();
	events->erase(std::remove_if(events->begin(), events->end(), [](const Event &e) {
		return e.note() && (e.bytes[0] & 15) == 9 && (e.bytes[1] < 31 || e.bytes[1] > 87); }), events->end());
	return int(before - events->size());
}

QVector<int> Tunes::missing(const QVector<Event> &events, const QByteArray &instruments)
{
	QSet<int> there;
	for (qsizetype at = 0; at + 6 <= instruments.size() && uint8_t(instruments[at]) != 0xff; at += 6)
		there.insert(uint8_t(instruments[at + 1]) << 8 | uint8_t(instruments[at]));
	QVector<int> out;
	int bank[16] = {};
	for (const Event &e : events)
	{
		const int status = uint8_t(e.bytes[0]), channel = status & 15;
		int want = -1;
		if ((status & 0xf0) == 0xb0 && e.bytes[1] == 114)
			bank[channel] = uint8_t(e.bytes[2]);
		else if ((status & 0xf0) == 0xc0 && channel != 9)
			want = bank[channel] << 8 | uint8_t(e.bytes[1]);
		else if (e.note() && channel == 9)
			want = 127 << 8 | uint8_t(e.bytes[1]);
		if (want >= 0 && !there.contains(want) && !out.contains(want))
			out << want;
	}
	return out;
}

int Tunes::bars(const QVector<Event> &events)
{
	double beats = 4, perTick = 1.0 / (0.5 * TicksASecond), bar = 0, quarters = 4;
	int time = 0;
	for (const Event &e : events)
	{
		bar += (e.at - time) * perTick / quarters;
		time = e.at;
		if (isTempo(e.bytes) && big(e.bytes, 3, 3))
			perTick = 1 / (big(e.bytes, 3, 3) * 1e-6 * TicksASecond);
		else if (e.bytes.size() >= 5 && uint8_t(e.bytes[0]) == 0xff && e.bytes[1] == 0x58 && e.bytes[3])
		{
			beats = uint8_t(e.bytes[3]);
			quarters = beats * 4 / double(1 << std::min(6, int(e.bytes[4])));
		}
	}
	return int(bar + 0.999);
}

QByteArray Tunes::render(const QVector<Event> &events)
{
	const int length = int((seconds(events) + 0.5) * RenderRate);
	std::vector<float> out(size_t(length), 0.f);
	int patch[16] = {}, volume[16], expression[16];
	std::fill(volume, volume + 16, 100);
	std::fill(expression, expression + 16, 127);
	quint32 noise = 1;
	for (const Event &e : events)
	{
		const int status = uint8_t(e.bytes[0]), channel = status & 15;
		if ((status & 0xf0) == 0xc0)
			patch[channel] = uint8_t(e.bytes[1]);
		else if ((status & 0xf0) == 0xb0 && (e.bytes[1] == 7 || e.bytes[1] == 11))
			(e.bytes[1] == 7 ? volume : expression)[channel] = uint8_t(e.bytes[2]);
		if (!e.note() || !e.bytes[2])
			continue;
		const double loud = e.bytes[2] / 127.0 * volume[channel] / 127.0 * expression[channel] / 127.0;
		const bool drum = channel == 9;
		// Pianos, bells, guitars and basses die away; the rest hold.
		const bool plucked = patch[channel] < 16 || (patch[channel] >= 24 && patch[channel] < 40) || patch[channel] >= 104;
		const double hold = drum ? 0.15 : double(e.length) / TicksASecond, release = drum ? 0.02 : 0.08, die = drum ? 25 : plucked ? 3 : 0;
		const double step = 440 * std::pow(2, (e.bytes[1] - 69) / 12.0) / RenderRate;
		const int from = int(double(e.at) / TicksASecond * RenderRate), n = int((hold + release) * RenderRate);
		double phase = 0;
		for (int i = 0; i < n && from + i < length; i++)
		{
			const double t = double(i) / RenderRate;
			double level = loud * std::min(1.0, t / 0.005) * std::exp(-die * t);
			if (t > hold)
				level *= 1 - (t - hold) / release;
			double v;
			if (drum)
			{
				noise = noise * 1103515245u + 12345u;
				v = double(noise >> 16 & 0x7fff) / 16384 - 1;
			}
			else
			{
				phase += step;
				phase -= std::floor(phase);
				v = std::sin(phase * 2 * M_PI) + 0.35 * std::sin(phase * 4 * M_PI) + 0.15 * std::sin(phase * 6 * M_PI);
			}
			out[size_t(from + i)] += float(v * level);
		}
	}
	float most = 1e-6f;
	for (float v : out)
		most = std::max(most, std::fabs(v));
	QByteArray samples(length, char(0x80));
	for (int i = 0; i < length; i++)
		samples[i] = char(uint8_t(128 + int(out[size_t(i)] / most * 110)));
	return samples;
}

double Tunes::seconds(const QVector<Event> &events)
{
	int last = 0;
	for (const Event &e : events)
		last = std::max(last, e.at + e.length);
	return double(last) / TicksASecond;
}

QStringList Tunes::names(const QByteArray &record0)
{
	QStringList out;
	for (int i = 0; i < Places; i++)
		out << QString();
	static const QRegularExpression line(QStringLiteral("^(\\S+?)(?:\\.xmi)?\\s+(\\S)\\s+\\d+"), QRegularExpression::CaseInsensitiveOption);
	// A tune's number is the character it had as a key in the composer's program: '1' is 49.
	for (const QByteArray &l : record0.split('\n'))
	{
		if (l.startsWith('#'))
			break;
		if (const auto m = line.match(QString::fromLatin1(l).trimmed()); m.hasMatch() && m.captured(2)[0].unicode() < Places)
			out[m.captured(2)[0].unicode()] = m.captured(1);
	}
	return out;
}
