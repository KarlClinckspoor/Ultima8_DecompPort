#include "data/anims.h"

#include <QObject>

#include <algorithm>

#include "data/flex.h"

namespace Anims
{

static bool fail(QString *error, const QString &why)
{
	if (error)
		*error = why;
	return false;
}

static void put32(QByteArray *out, qsizetype at, uint32_t v)
{
	for (int i = 0; i < 4; i++)
		(*out)[at + i] = char(v >> (8 * i) & 0xff);
}

Step Step::decode(const char *p)
{
	const uint16_t a = read16(p), b = read16(p + 2), c = read16(p + 4);
	Step s;
	s.frame = a & 0x7ff;
	s.special = a & 0x800;
	s.high = a >> 12;
	s.dz = int8_t(b & 0xff);
	s.sound = b >> 8;
	s.distance = (c & 0x1ff) - (c & 0x100 ? 0x200 : 0);
	s.onGround = c & 0x200;
	s.reach = c >> 10 & 7;
	s.flipped = c & 0x2000;
	s.callsScript = c & 0x4000;
	s.last = c & 0x8000;
	return s;
}

void Step::encode(char *p) const
{
	const uint16_t v[3] = {uint16_t((frame & 0x7ff) | (special ? 0x800 : 0) | high << 12), uint16_t((dz & 0xff) | sound << 8),
		uint16_t((distance & 0x1ff) | (onGround ? 0x200 : 0) | (reach & 7) << 10 | (flipped ? 0x2000 : 0) | (callsScript ? 0x4000 : 0) | (last ? 0x8000 : 0))};
	for (int i = 0; i < 3; i++)
	{
		p[i * 2] = char(v[i] & 0xff);
		p[i * 2 + 1] = char(v[i] >> 8);
	}
}

bool Step::operator==(const Step &o) const
{
	char a[StepBytes], b[StepBytes];
	encode(a);
	o.encode(b);
	return memcmp(a, b, StepBytes) == 0;
}

bool read(const QByteArray &file, All *out, QString *error)
{
	out->clear();
	const qint64 size = file.size();
	if (size < ShapeCount * 4)
		return fail(error, QObject::tr("it is cut short"));
	for (int s = 0; s < ShapeCount; s++)
	{
		const uint32_t table = read32(file.constData() + s * 4);
		if (!table)
			continue;
		if (qint64(table) + SetCount * 4 > size)
			return fail(error, QObject::tr("shape %1's animations are outside of it").arg(s));
		Set &set = (*out)[s];
		for (int a = 0; a < SetCount; a++)
		{
			const uint32_t at = read32(file.constData() + table + a * 4);
			if (!at)
				continue;
			const qint64 length = at < size ? HeadBytes + qint64(uint8_t(file[at])) * Directions * StepBytes : 0;
			if (!length || at + length > size)
				return fail(error, QObject::tr("animation %1 of shape %2 is outside of it").arg(a).arg(s));
			set.insert(a, file.mid(at, length));
		}
	}
	return true;
}

QByteArray write(const All &all)
{
	QByteArray out(ShapeCount * 4, '\0');
	for (auto s = all.cbegin(); s != all.cend(); ++s)
	{
		if (s.key() < 0 || s.key() >= ShapeCount || s->isEmpty())
			continue;
		const qsizetype table = out.size();
		put32(&out, s.key() * 4, uint32_t(table));
		out.append(SetCount * 4, '\0');
		for (auto a = s->cbegin(); a != s->cend(); ++a)
		{
			put32(&out, table + a.key() * 4, uint32_t(out.size()));
			out += a.value();
		}
	}
	return out;
}

static qsizetype placeOf(const QByteArray &anim, int direction, int n)
{
	return HeadBytes + (qsizetype(direction) * steps(anim) + n) * StepBytes;
}

Step step(const QByteArray &anim, int direction, int n)
{
	const qsizetype at = placeOf(anim, direction, n);
	return n >= 0 && n < steps(anim) && at + StepBytes <= anim.size() ? Step::decode(anim.constData() + at) : Step();
}

void setStep(QByteArray *anim, int direction, int n, const Step &s)
{
	const qsizetype at = placeOf(*anim, direction, n);
	if (n >= 0 && n < steps(*anim) && at + StepBytes <= anim->size())
		s.encode(anim->data() + at);
}

QByteArray resized(const QByteArray &anim, int count)
{
	const int had = steps(anim);
	count = std::clamp(count, 1, int(MostSteps));
	QByteArray out = anim.left(HeadBytes).leftJustified(HeadBytes, '\0') + QByteArray(qsizetype(count) * Directions * StepBytes, '\0');
	out[0] = char(count);
	for (int d = 0; d < Directions; d++)
		for (int n = 0; n < count; n++)
		{
			Step s = step(anim, d, std::min(n, had - 1));
			if (n >= had)
			{
				s.special = s.callsScript = false;
				s.dz = s.sound = s.distance = s.reach = 0;
			}
			setStep(&out, d, n, s);
		}
	return out;
}

QString name(int set)
{
	static const QMap<int, const char *> names = {{0, QT_TR_NOOP("walk")}, {1, QT_TR_NOOP("run")}, {2, QT_TR_NOOP("stand")},
		{3, QT_TR_NOOP("jump up")}, {4, QT_TR_NOOP("stand up")}, {5, QT_TR_NOOP("draw the weapon")}, {6, QT_TR_NOOP("put the weapon away")},
		{7, QT_TR_NOOP("attack")}, {8, QT_TR_NOOP("advance")}, {9, QT_TR_NOOP("retreat")}, {10, QT_TR_NOOP("running leap")},
		{11, QT_TR_NOOP("shake the head")}, {12, QT_TR_NOOP("step")}, {13, QT_TR_NOOP("stumble back")}, {14, QT_TR_NOOP("die")},
		{15, QT_TR_NOOP("stand in combat")}, {16, QT_TR_NOOP("land")}, {17, QT_TR_NOOP("jump")}, {18, QT_TR_NOOP("airwalk jump")},
		{27, QT_TR_NOOP("cast 1")}, {28, QT_TR_NOOP("cast 2")}, {29, QT_TR_NOOP("cast 3")}, {30, QT_TR_NOOP("cast 4")}, {31, QT_TR_NOOP("cast 5")},
		{32, QT_TR_NOOP("look left")}, {33, QT_TR_NOOP("look right")}, {34, QT_TR_NOOP("kneel down")}, {35, QT_TR_NOOP("kneel")},
		{42, QT_TR_NOOP("balance on an edge")}, {44, QT_TR_NOOP("fall back")}, {45, QT_TR_NOOP("hang")}, {46, QT_TR_NOOP("climb up")},
		{47, QT_TR_NOOP("fidget 1")}, {48, QT_TR_NOOP("fidget 2")}, {49, QT_TR_NOOP("kneel 2")}, {50, QT_TR_NOOP("get up from the knees")},
		{51, QT_TR_NOOP("sit down")}, {52, QT_TR_NOOP("get up from sitting")}, {53, QT_TR_NOOP("talk")}, {55, QT_TR_NOOP("work")},
		{56, QT_TR_NOOP("drown")}, {57, QT_TR_NOOP("burn")}, {58, QT_TR_NOOP("kick")}, {59, QT_TR_NOOP("begin to block")}, {60, QT_TR_NOOP("end the block")}};
	if (set >= 19 && set <= 26)
		return QObject::tr("climb %1").arg((set - 17) * 8);
	return names.contains(set) ? QObject::tr(names[set]) : QString();
}

int lastFrame(const QByteArray &anim)
{
	int most = -1;
	for (qsizetype at = HeadBytes; at + StepBytes <= anim.size(); at += StepBytes)
		most = std::max(most, Step::decode(anim.constData() + at).frame);
	return most;
}

QByteArray asFlex(const QByteArray &file, QString *error)
{
	All all;
	if (!read(file, &all, error))
		return QByteArray();
	QVector<QByteArray> records(ShapeCount);
	for (auto s = all.cbegin(); s != all.cend(); ++s)
		for (auto a = s->cbegin(); a != s->cend(); ++a)
			records[s.key()] += char(a.key()) + a.value();
	QByteArray head(0x80 + ShapeCount * 8, '\0');
	put32(&head, 0x54, ShapeCount);
	return buildFlex(head, records, false);
}

QByteArray fromFlex(const QByteArray &flex, QString *error)
{
	Flex f;
	if (!f.setData(flex, QStringLiteral("ANIM.DAT"), error))
		return QByteArray();
	All all;
	for (int s = 0; s < f.count() && s < ShapeCount; s++)
	{
		const QByteArray r = f.record(s);
		for (qsizetype at = 0; at < r.size();)
		{
			const int a = uint8_t(r[at]);
			const qsizetype length = at + 1 < r.size() ? HeadBytes + qsizetype(uint8_t(r[at + 1])) * Directions * StepBytes : 0;
			if (a >= SetCount || !length || at + 1 + length > r.size())
			{
				fail(error, QObject::tr("shape %1's animations are damaged").arg(s));
				return QByteArray();
			}
			all[s].insert(a, r.mid(at + 1, length));
			at += 1 + length;
		}
	}
	return write(all);
}

}
