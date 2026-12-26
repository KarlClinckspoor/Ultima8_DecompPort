#include "data/voices.h"

#include <QCoreApplication>
#include <QRegularExpression>
#include <QSet>
#include <QtEndian>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <functional>

#include "data/flex.h"
#include "data/ucdecomp.h"
#include "data/ucode.h"
#include "data/world.h"

namespace Voices
{

static QString tr(const char *text)
{
	return QCoreApplication::translate("Voices", text);
}

static const char nobodySays[] = "\x01";

// ---- Files ----

QByteArray Phrase::said() const
{
	int n = int(text.size());
	while (n > 0 && text[n - 1] == ' ')
		n--;
	return text.left(n);
}

QString nameOf(const QString &path)
{
	static const QRegularExpression form(QStringLiteral("(?:^|/)([A-Z])([0-9]{1,5})\\.FLX$"), QRegularExpression::CaseInsensitiveOption);
	const auto m = form.match(path);
	return m.hasMatch() ? m.captured(1).toUpper() + QString::number(m.captured(2).toInt()) : QString();
}

QString fileName(const QString &name)
{
	return QStringLiteral("SOUND/%1.FLX").arg(name);
}

int shapeOf(const QString &name)
{
	return name.mid(1).toInt();
}

QString nameFor(int shape, char language)
{
	return QLatin1Char(language) + QString::number(shape);
}

bool read(const QByteArray &file, QVector<Phrase> *out, QString *error)
{
	Flex f;
	out->clear();
	if (!f.setData(file, tr("The speech file"), error))
		return false;
	QList<QByteArray> texts = f.record(0).split('\0');
	if (!texts.isEmpty() && texts.last().isEmpty())
		texts.removeLast();
	for (int i = 0; i < texts.size(); i++)
		if (texts[i] != nobodySays)
			out->append({texts[i], f.record(i + 1)});
	return true;
}

QByteArray build(const QVector<Phrase> &phrases)
{
	QByteArray head(0x80, '\0');
	std::fill(head.begin(), head.begin() + 0x52, char(0x1a));
	head[0x58] = 9;
	QVector<QByteArray> records(std::max(64, int(phrases.size()) + 1));
	if (phrases.isEmpty())
		records[0] = nobodySays;
	for (int i = 0; i < phrases.size(); i++)
	{
		if (i)
			records[0] += '\0';
		records[0] += phrases[i].text;
		records[i + 1] = phrases[i].sound;
	}
	return buildFlex(head, records, true);
}

int textBytes(const QVector<Phrase> &phrases)
{
	int n = 0;
	for (const Phrase &p : phrases)
		n += int(p.text.size()) + 1;
	return n;
}

// ---- Phrases ----

QString whyNot(const QByteArray &text)
{
	if (text.trimmed().isEmpty())
		return tr("There is no text.");
	if (text.startsWith(' '))
		return tr("The game leaves out the spaces a line begins with, so the text cannot begin with one.");
	if (text.size() > MaxPhrase)
		return tr("The text is %1 letters long; the game takes up to %2 in one recording. Give the line several.").arg(text.size())
			.arg(int(MaxPhrase));
	for (char c : text)
		if (uint8_t(c) < 0x20)
			return tr("The text has a line break, a tab or another letter that cannot be shown.");
	return QString();
}

int indexOf(const QVector<Phrase> &phrases, const QByteArray &text)
{
	const QByteArray said = Phrase{text, {}}.said();
	for (int i = 0; i < phrases.size(); i++)
		if (phrases[i].said() == said)
			return i;
	return -1;
}

int put(QVector<Phrase> *phrases, const Phrase &phrase)
{
	if (const int at = indexOf(*phrases, phrase.text); at >= 0)
	{
		(*phrases)[at].sound = phrase.sound;
		return at;
	}
	int at = 0;
	while (at < phrases->size() && !phrase.text.startsWith((*phrases)[at].said()))
		at++;
	phrases->insert(at, phrase);
	return at;
}

Heard hear(const QVector<Phrase> &phrases, const QByteArray &line)
{
	Heard out;
	QByteArray left = line;
	left.replace('\t', ' ');
	for (;;)
	{
		int spaces = 0;
		while (spaces < left.size() && left[spaces] == ' ')
			spaces++;
		left = left.mid(spaces);
		if (left.isEmpty())
			return out;
		int at = 0;
		while (at < phrases.size() && !left.startsWith(phrases[at].said()))
			at++;
		const int size = at < phrases.size() ? int(phrases[at].said().size()) : 0;
		if (!size || !phrases[at].recorded())
		{
			if (!out.phrases.isEmpty())
				out.lost = left;
			return out;
		}
		out.phrases << at;
		left = left.mid(size);
	}
}

// ---- Compression: Speech Compression's Sonarc ----
//
// Blocks of up to 1024 samples: a word, the block's length in bytes; a word, how many samples; a word that
// makes all its words XOR to 0xaced; a byte, the coding (8 to 21); a byte, the order of the filter; its
// coefficients, words, in 4096ths; then the samples' differences from what the filter foresees, packed
// from the lowest bit up. Before a block's first sample the filter sees samples of 0.

enum { HeaderBytes = 32, TableBytes = 256, BlockSamples = 1024, Order = 10, Check = 0xaced };

struct Widths
{
	uint8_t prefix[9], value[9], flip[9];	// by how many ones a code begins with
};

static const Widths &widths(int coding)
{
	// Codings 8 to 14 begin at 1 bit a value; 15 to 21 the same, with -1 taken out as a single bit.
	static const std::vector<Widths> all = [] {
		std::vector<Widths> out;
		for (int extra = 0; extra < 2; extra++)
			for (int first = 1; first <= 7; first++)
			{
				Widths w;
				const int most = 8 - first;	// the prefix's bits at most: the ones, and a 0 unless it is full
				for (int k = 0; k < 9; k++)
				{
					const int n = std::max(0, k - extra);
					if (extra && k == 0)
					{
						w.prefix[k] = 0;
						w.value[k] = 1;
						w.flip[k] = 0;
						continue;
					}
					w.prefix[k] = uint8_t(std::min(n + 1, most) + extra);
					w.value[k] = uint8_t(n == 0 ? first : std::min(first + n - 1, 7));
					w.flip[k] = n == 0 ? 0 : 0xff;
				}
				out.push_back(w);
			}
		return out;
	}();
	return all[size_t(coding - 8)];
}

static int ones(unsigned bits)
{
	int n = 0;
	while (n < 8 && (bits >> n & 1))
		n++;
	return n;
}

// The difference a code stands for: bits, its value after the prefix.
static uint8_t valueOf(const Widths &w, int k, unsigned bits)
{
	const int n = w.value[k];
	bits &= (1u << n) - 1;
	const uint8_t high = uint8_t((bits >> (n - 1) & 1 ? 0xff : 0) ^ w.flip[k]);
	return uint8_t(high << n | bits);
}

struct Code
{
	uint16_t bits = 0;
	uint8_t size = 0;	// 0: none
};

// For each coding, the shortest code of each difference.
static const Code *codes(int coding)
{
	static const std::vector<std::array<Code, 256>> all = [] {
		std::vector<std::array<Code, 256>> out(14);
		for (int c = 0; c < 14; c++)
		{
			const Widths &w = widths(c + 8);
			for (int k = 0; k < 9; k++)
			{
				const int size = w.prefix[k] + w.value[k];
				for (unsigned x = 0; x < 1u << size; x++)
				{
					if ((size < 8 && x == (1u << size) - 1) || ones(x) != k)	// the first: the next code would add to it
						continue;
					Code &code = out[c][valueOf(w, k, x >> w.prefix[k])];
					if (!code.size || size < code.size)
						code = {uint16_t(x), uint8_t(size)};
				}
			}
		}
		return out;
	}();
	return all[size_t(coding - 8)].data();
}

static uint8_t foreseen(const int16_t *coefficients, int order, const uint8_t *sample)
{
	int32_t sum = 0;
	for (int i = 0; i < order; i++)
		sum += int32_t(int8_t(sample[-1 - i] ^ 0x80)) * coefficients[i];
	const uint32_t u = uint32_t(sum);
	return uint8_t((u >> 12) + (u >> 11 & 1));
}

static bool unpack(const QByteArray &from, int at, int end, QByteArray *out)
{
	const auto *p = reinterpret_cast<const uint8_t *>(from.constData());
	while (at < end)
	{
		if (at + 8 > end)
			return false;
		const int size = read16(from.constData() + at), count = read16(from.constData() + at + 2);
		const int coding = p[at + 6], order = p[at + 7], data = at + 8 + 2 * order;
		if (size < 8 + 2 * order || at + size > end || coding < 8 || coding > 21 || !count)
			return false;
		uint16_t check = 0;
		for (int i = 0; i + 1 < size; i += 2)	// one of an odd length has its last byte unchecked
			check ^= read16(from.constData() + at + i);
		if (check != Check)
			return false;
		std::vector<int16_t> coefficients;
		for (int i = 0; i < order; i++)
			coefficients.push_back(int16_t(read16(from.constData() + at + 8 + 2 * i)));
		const Widths &w = widths(coding);
		std::vector<uint8_t> block(size_t(order + count), 0);
		qint64 bit = qint64(data) * 8;
		const qint64 last = qint64(at + size) * 8;
		auto take = [&](qint64 b) {
			unsigned v = 0;
			for (int i = 0; i < 3 && b / 8 + i < end; i++)
				v |= unsigned(p[b / 8 + i]) << (8 * i);
			return v >> (b % 8);
		};
		for (int i = 0; i < count; i++)
		{
			const unsigned bits = take(bit);
			const int k = ones(bits);
			block[size_t(order + i)] = valueOf(w, k, bits >> w.prefix[k]) ^ 0x80;
			bit += w.prefix[k] + w.value[k];
			if (bit > last && i < count - 1)	// that one sample too many is not whole
				return false;
		}
		for (int i = 0; i < count; i++)
		{
			uint8_t *s = block.data() + order + i;
			*s = uint8_t(*s - foreseen(coefficients.data(), order, s));
		}
		out->append(reinterpret_cast<const char *>(block.data()) + order, count);
		at += size;
	}
	return true;
}

int samplesIn(const QByteArray &record)
{
	return record.size() < HeaderBytes ? 0 : int(read32(record.constData()));
}

bool decode(const QByteArray &record, QByteArray *samples, int *rate, QString *error)
{
	samples->clear();
	const int count = samplesIn(record);
	bool ok = record.size() > HeaderBytes && count > 0 && count <= 0x1000000;
	const int start = count > FirstChunk ? HeaderBytes + TableBytes : HeaderBytes;
	// Four of the game's own have one sample more than they say.
	if (!ok || !unpack(record, start, int(record.size()), samples) || samples->size() < count || samples->size() > count + 1)
	{
		if (error)
			*error = tr("The recording is damaged, or packed in another way.");
		return false;
	}
	samples->truncate(count);
	if (rate)
		*rate = read16(record.constData() + 4);
	return true;
}

static void put16(QByteArray *out, int v)
{
	out->append(char(v & 0xff));
	out->append(char(v >> 8 & 0xff));
}

// A filter that foresees each sample from those before it (Levinson and Durbin's way).
static std::vector<int16_t> filterFor(const uint8_t *samples, int count)
{
	double r[Order + 1] = {}, a[Order + 1] = {};
	std::vector<double> x;
	for (int i = 0; i < count; i++)
		x.push_back((samples[i] - 128) * (0.5 - 0.5 * std::cos(2 * M_PI * (i + 0.5) / count)));
	for (int lag = 0; lag <= Order; lag++)
		for (int i = lag; i < count; i++)
			r[lag] += x[size_t(i)] * x[size_t(i - lag)];
	if (count <= Order || r[0] < 1)
		return {};
	double error = r[0] * 1.0001;
	for (int i = 1; i <= Order; i++)
	{
		double k = r[i];
		for (int j = 1; j < i; j++)
			k -= a[j] * r[i - j];
		k /= error;
		double b[Order + 1];
		std::copy(a, a + Order + 1, b);
		a[i] = k;
		for (int j = 1; j < i; j++)
			a[j] = b[j] - k * b[i - j];
		error *= 1 - k * k;
	}
	std::vector<int16_t> out;
	for (int i = 1; i <= Order; i++)
	{
		const double c = std::round(-a[i] * 4096);
		if (!(std::fabs(c) < 32767))
			return {};
		out.push_back(int16_t(c));
	}
	return out;
}

static QByteArray packBlock(const uint8_t *samples, int count)
{
	QByteArray best;
	for (const std::vector<int16_t> &filter : {filterFor(samples, count), std::vector<int16_t>()})
	{
		const int order = int(filter.size());
		if (!best.isEmpty() && !order && best[7] == 0)
			break;		// the same again
		std::vector<uint8_t> block(size_t(order), 0), differences;
		block.insert(block.end(), samples, samples + count);
		for (int i = 0; i < count; i++)
		{
			const uint8_t *s = block.data() + order + i;
			differences.push_back(uint8_t(*s + foreseen(filter.data(), order, s)) ^ 0x80);
		}
		int coding = 0;
		qint64 least = 0;
		for (int c = 8; c <= 21; c++)
		{
			const Code *all = codes(c);
			qint64 size = 0;
			for (uint8_t d : differences)
				size += all[d].size ? all[d].size : 1 << 20;
			if (!coding || size < least)
			{
				coding = c;
				least = size;
			}
		}
		QByteArray out;
		put16(&out, 0);
		put16(&out, count);
		put16(&out, 0);
		out.append(char(coding));
		out.append(char(order));
		for (int16_t c : filter)
			put16(&out, uint16_t(c));
		const Code *all = codes(coding);
		uint32_t bits = 0;
		int held = 0;
		for (uint8_t d : differences)
		{
			bits |= uint32_t(all[d].bits) << held;
			for (held += all[d].size; held >= 8; held -= 8, bits >>= 8)
				out.append(char(bits & 0xff));
		}
		if (held)
			out.append(char(bits & 0xff));
		if (out.size() % 2)
			out.append('\0');
		out[0] = char(out.size() & 0xff);
		out[1] = char(out.size() >> 8);
		uint16_t check = Check;
		for (int i = 0; i < out.size(); i += 2)
			check ^= read16(out.constData() + i);
		out[4] = char(check & 0xff);
		out[5] = char(check >> 8);
		if (best.isEmpty() || out.size() < best.size())
			best = out;
	}
	return best;
}

static QByteArray packChunk(const QByteArray &samples)
{
	QByteArray out;
	for (int at = 0; at < samples.size(); at += BlockSamples)
		out += packBlock(reinterpret_cast<const uint8_t *>(samples.constData()) + at, std::min(int(BlockSamples), int(samples.size()) - at));
	return out;
}

QByteArray encode(QByteArray samples)
{
	samples.truncate(MaxSamples);
	if (samples.isEmpty())
		samples = QByteArray(1, char(0x80));
	const bool pieces = samples.size() > FirstChunk;
	// The game counts the last piece by what is left over, and there must be some.
	if (pieces && samples.size() % NextChunk == 0)
	{
		if (samples.size() == MaxSamples)
			samples.chop(BlockSamples);
		else
			samples.append(QByteArray(BlockSamples, char(0x80)));
	}
	for (;;)
	{
		QByteArray data;
		QVector<QPair<int, int>> table;
		bool fits = true;
		const int start = HeaderBytes + (pieces ? int(TableBytes) : 0);
		for (int at = 0; at < samples.size();)
		{
			const int size = std::min(int(at ? NextChunk : FirstChunk), int(samples.size()) - at);
			const QByteArray chunk = packChunk(samples.mid(at, size));
			// It is read into room for the samples it makes.
			fits = fits && (size < NextChunk || chunk.size() <= size);
			table.append({at + HeaderBytes, start + int(data.size())});
			data += chunk;
			at += size;
		}
		if (!fits)
		{
			for (char &c : samples)
				c = char(128 + (int(uint8_t(c)) - 128) * 3 / 4);
			continue;
		}
		table.append({int(samples.size()) + HeaderBytes, start + int(data.size())});
		QByteArray out;
		put16(&out, int(samples.size() & 0xffff));
		put16(&out, int(samples.size() >> 16));
		put16(&out, Rate);
		out.append('\1');
		out.append(QByteArray(HeaderBytes - out.size(), '\0'));
		if (pieces)
		{
			for (const auto &t : table)
				for (int v : {t.first, t.second})
				{
					put16(&out, v & 0xffff);
					put16(&out, v >> 16);
				}
			out.append(QByteArray(start - out.size(), '\0'));
		}
		return out + data;
	}
}

// ---- WAV ----

QByteArray writeWav(const QByteArray &samples, int rate)
{
	QByteArray out;
	auto put32 = [&](quint32 v) {
		put16(&out, int(v & 0xffff));
		put16(&out, int(v >> 16));
	};
	out += "RIFF";
	put32(quint32(36 + samples.size() + samples.size() % 2));
	out += "WAVEfmt ";
	put32(16);
	put16(&out, 1);
	put16(&out, 1);
	put32(quint32(rate));
	put32(quint32(rate));
	put16(&out, 1);
	put16(&out, 8);
	out += "data";
	put32(quint32(samples.size()));
	out += samples;
	if (samples.size() % 2)
		out += '\0';
	return out;
}

bool readWav(const QByteArray &file, bool even, QByteArray *samples, QString *error)
{
	auto bad = [&](const QString &why) {
		if (error)
			*error = why;
		return false;
	};
	if (file.size() < 12 || !file.startsWith("RIFF") || file.mid(8, 4) != "WAVE")
		return bad(tr("This is not a WAV file. Save the recording as WAV first."));
	int format = 0, channels = 0, bits = 0, rate = 0;
	QByteArray data;
	for (qint64 at = 12; at + 8 <= file.size();)
	{
		const QByteArray kind = file.mid(at, 4);
		const qint64 size = std::min<qint64>(read32(file.constData() + at + 4), file.size() - at - 8);
		const char *p = file.constData() + at + 8;
		if (kind == "fmt " && size >= 16)
		{
			format = read16(p);
			channels = read16(p + 2);
			rate = int(read32(p + 4));
			bits = read16(p + 14);
			if (format == 0xfffe && size >= 26)
				format = read16(p + 24);
		}
		else if (kind == "data" && data.isEmpty())
			data = file.mid(at + 8, size);
		at += 8 + size + size % 2;
	}
	const bool real = format == 3 && (bits == 32 || bits == 64);
	if (!real && !(format == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32)))
		return bad(tr("This WAV is packed in a way the editor does not read. Save it with plain (PCM) samples."));
	if (channels < 1 || channels > 64 || rate < 1000 || rate > 1000000)
		return bad(tr("This WAV is damaged."));
	const int step = channels * bits / 8;
	const qint64 count = data.size() / step;
	if (!count)
		return bad(tr("There is no sound in this WAV."));
	if (count > qint64(rate) * MaxSamples / Rate)
		return bad(tr("The recording is %1 seconds long; the game can play up to %2.").arg(count / rate).arg(MaxSamples / Rate));
	std::vector<double> in(size_t(count), 0.0);
	for (qint64 i = 0; i < count; i++)
		for (int c = 0; c < channels; c++)
		{
			const uchar *p = reinterpret_cast<const uchar *>(data.constData()) + i * step + c * bits / 8;
			double v = 0;
			if (real)
				v = bits == 32 ? double(qFromLittleEndian<float>(p)) : qFromLittleEndian<double>(p);
			else if (bits == 8)
				v = (p[0] - 128) / 128.0;
			else if (bits == 16)
				v = qFromLittleEndian<qint16>(p) / 32768.0;
			else if (bits == 24)
				v = qint32(quint32(p[0]) << 8 | quint32(p[1]) << 16 | quint32(p[2]) << 24) / 2147483648.0;
			else
				v = qFromLittleEndian<qint32>(p) / 2147483648.0;
			in[size_t(i)] += std::isfinite(v) ? v / channels : 0;
		}

	// To the game's rate, leaving out what is too high for it.
	std::vector<double> out;
	const double ratio = double(rate) / Rate, cut = std::min(1.0, 1 / ratio) * (rate == Rate ? 1 : 0.95);
	if (rate == Rate)
		out = in;
	else
	{
		const int reach = int(std::ceil(16 / cut));
		const qint64 many = std::max<qint64>(1, qint64(count / ratio));
		for (qint64 i = 0; i < many; i++)
		{
			const double at = i * ratio;
			const qint64 mid = qint64(std::floor(at));
			double sum = 0;
			for (qint64 j = std::max<qint64>(0, mid - reach + 1); j <= std::min(count - 1, mid + reach); j++)
			{
				const double d = at - j, x = M_PI * d * cut;
				sum += in[size_t(j)] * cut * (std::fabs(x) < 1e-9 ? 1 : std::sin(x) / x) * (0.5 + 0.5 * std::cos(M_PI * d / (reach + 1)));
			}
			out.push_back(sum);
		}
	}
	if (even)
	{
		double power = 0, most = 0;
		int loud = 0;
		for (double v : out)
		{
			most = std::max(most, std::fabs(v));
			if (std::fabs(v) > 0.01)
			{
				power += v * v;
				loud++;
			}
		}
		if (loud)
		{
			const double gain = std::min(0.2 / std::sqrt(power / loud), 0.98 / most);
			for (double &v : out)
				v *= gain;
		}
	}
	samples->clear();
	for (double v : out)
		samples->append(char(std::clamp(int(std::lround(v * 128)) + 128, 0, 255)));
	return true;
}

// ---- Lines ----

QVector<Line> lines(const World &w)
{
	using namespace Ucast;
	QHash<int, int> shapes;		// of the characters
	for (int m : w.mapNumbers())
		for (const MapItem &i : w.map(m).items)
			if (!i.deleted && i.source == MapItem::Npc && i.parent < 0 && i.record > 0)
				shapes.insert(i.record, i.shape);
	QVector<Line> out;
	const Usecode &u = w.usecode();
	for (int c = 0; c < u.classCount(); c++)
	{
		if (!u.hasClass(c))
			continue;
		QVector<Ucdecomp::Routine> routines;
		if (!Ucdecomp::decompile(u.record(c), c, &routines, nullptr))
			continue;
		Line own;
		own.classId = c;
		if (c < NpcClassBase)
			own.shape = c;
		else if (c < UsecodeEggClassBase && shapes.contains(c - NpcClassBase))
		{
			own.npc = c - NpcClassBase;
			own.shape = shapes[own.npc];
		}
		for (const Ucdecomp::Routine &r : routines)
		{
			own.offset = r.start;
			own.routine = u.routineAt(c, r.start);
			QSet<QByteArray> said;
			auto add = [&](Line l, const QByteArray &text, bool whole) {
				l.text = text;
				l.whole = whole;
				const QByteArray key = text + '\0' + QByteArray::number(l.shape) + '/' + QByteArray::number(l.npc);
				if (text.trimmed().isEmpty() || said.contains(key))
					return;
				said.insert(key);
				out.append(l);
			};
			if (!r.lifted)
			{
				// Its strings; those of a menu cannot be told from what is said.
				const QByteArray code = u.code(c);
				std::vector<Ucode::Instruction> all;
				if (Ucode::decode(code, &all, nullptr))
					for (const Ucode::Instruction &i : all)
						if (i.op == 0x0d && i.at >= r.start && i.at < r.end)
							if (const QByteArray text = code.mid(i.at + 3, i.size - 4); text.trimmed().contains(' '))
								add(own, text, true);
				continue;
			}
			// Variables that only ever have one number: who speaks is often in one.
			QHash<QString, int> known;
			std::function<void(const Block &)> assigned = [&](const Block &b) {
				for (const S &s : b)
				{
					if (s->kind == Stmt::Assign)
					{
						const int v = s->expr && s->expr->kind == Expr::Const ? int(s->expr->v) : -1;
						known[s->lhs] = known.contains(s->lhs) && known[s->lhs] != v ? -1 : v;
					}
					assigned(s->a);
					assigned(s->b);
					assigned(s->pre);
				}
			};
			assigned(r.tree);
			// The shape an item in a variable is known to have, where the code looks for one or asks.
			QHash<QString, int> kind;
			auto learn = [&](const S &s) {
				static const QRegularExpression search(QStringLiteral("#64, (\\w+), #37"));
				static const QRegularExpression asked(QStringLiteral("^\\(?Item::getType\\(&(local_\\d+)\\) == (\\w+)\\)?$"));
				if (!s->cond)
					return;
				const QString text = fmt(s->cond);
				if (s->kind == Stmt::While && text.startsWith(QLatin1String("search")))
				{
					const QString item = varNameOf(s->cond->v);
					auto all = search.globalMatch(text);
					const int shape = all.hasNext() ? all.next().captured(1).toInt(nullptr, 0) : 0;
					kind.remove(item);
					if (shape > 0 && !all.hasNext())
						kind[item] = shape;
				}
				else if (const auto m = asked.match(text); s->kind == Stmt::If && m.hasMatch())
					kind[m.captured(1)] = m.captured(2).toInt(nullptr, 0);
			};
			auto speaker = [&](const E &e) {
				Line l = own;
				if (e->kind == Expr::Var && e->s == QLatin1String("arg_6"))
					return l;
				l.shape = l.npc = -1;
				E of = e;
				if ((e->kind == Expr::Addr || e->kind == Expr::Ref || e->kind == Expr::Un) && !e->k.empty())
					of = e->k[0];
				int n = of->kind == Expr::Const ? int(of->v) : of->kind == Expr::Var ? known.value(of->s, -1) : -1;
				if (n == NoSpeaker)
					l.shape = NoSpeaker;
				else if (n > 0 && shapes.contains(n))
				{
					l.npc = n;
					l.shape = shapes[n];
				}
				else if (of->kind == Expr::Var)
					l.shape = kind.value(of->s, -1);
				return l;
			};
			// The fixed beginning of a text.
			std::function<bool(const E &, QByteArray *)> start = [&](const E &e, QByteArray *text) {
				if (e->kind == Expr::Str)
				{
					*text += e->bytes;
					return true;
				}
				if (e->kind == Expr::Cast && !e->k.empty())
					return start(e->k[0], text);
				if (e->kind == Expr::Bin && e->type == 's' && e->k.size() == 2)
					return start(e->k[0], text) && start(e->k[1], text);
				return false;
			};
			std::function<void(const E &)> look = [&](const E &e) {
				if (!e)
					return;
				if (e->kind == Expr::Call && e->s.startsWith(QLatin1String("Item::bark")) && e->k.size() == 2)
				{
					QByteArray text;
					const bool whole = start(e->k[1], &text);
					add(speaker(e->k[0]), text, whole);
				}
				else if (e->kind == Expr::Call && e->s != QLatin1String("list"))	// a list is of answers to choose from
					// A routine that says what it is given.
					for (const E &k : e->k)
					{
						QByteArray text;
						if (start(k, &text) && text.endsWith(' ') && text.trimmed().contains(' '))
							add(own, text, true);
					}
				for (const E &k : e->k)
					look(k);
				for (const E &k : e->hoist)
					look(k);
			};
			std::function<void(const Block &)> walk = [&](const Block &b) {
				const QHash<QString, int> before = kind;
				for (const S &s : b)
				{
					look(s->expr);
					look(s->cond);
					for (const E &e : s->chain)
						look(e);
					if (s->kind == Stmt::Assign && s->expr && s->expr->kind == Expr::Var && kind.contains(s->expr->s))
						kind[s->lhs] = kind[s->expr->s];
					else if (s->kind == Stmt::Assign)
						kind.remove(s->lhs);
					walk(s->pre);
					const QHash<QString, int> here = kind;
					learn(s);
					walk(s->a);
					kind = here;
					walk(s->b);
				}
				kind = before;
			};
			walk(r.tree);
		}
	}
	return out;
}

}
