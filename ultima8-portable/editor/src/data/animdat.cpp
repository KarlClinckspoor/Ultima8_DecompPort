#include "data/animdat.h"

#include <QFile>

static uint16_t rd16(const QByteArray &d, qint64 at)
{
	return uint16_t(uint8_t(d[at])) | uint16_t(uint8_t(d[at + 1])) << 8;
}

static uint32_t rd32(const QByteArray &d, qint64 at)
{
	return uint32_t(rd16(d, at)) | uint32_t(rd16(d, at + 2)) << 16;
}

static int sext(int v, int bits)
{
	const int sign = 1 << (bits - 1);
	return (v & (sign - 1)) - (v & sign);
}

bool AnimDat::load(const QString &path, QString *error)
{
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly))
	{
		if (error)
			*error = QStringLiteral("Cannot open %1").arg(path);
		return false;
	}
	data_ = f.readAll();
	if (data_.size() < 0x800 * 4)
	{
		if (error)
			*error = QStringLiteral("%1 is too short").arg(path);
		return false;
	}
	return true;
}

// The file starts with 0x800 shape offsets; a shape's offset leads to 64 action offsets
// (AnimHeader); an action is a 4-byte header and then frames * 8 steps of 6 bytes, the
// directions one after another.
QVector<AnimAction> AnimDat::actions(int shape) const
{
	QVector<AnimAction> out;
	if (shape < 0 || shape >= 0x800)
		return out;
	const qint64 size = data_.size();
	const uint32_t head = rd32(data_, shape * 4);
	if (!head || head + 64 * 4 > size)
		return out;
	for (int a = 0; a < 64; a++)
	{
		const uint32_t at = rd32(data_, head + a * 4);
		if (!at || at + 4 > size)
			continue;
		const uint16_t w0 = rd16(data_, at), w1 = rd16(data_, at + 2);
		AnimAction act;
		act.action = a;
		act.frames = w0 & 0xff;
		act.twoStep = w0 & 0x100;
		act.attack = w0 & 0x200;
		act.looping = w0 & 0x400;
		act.unstoppable = w0 & 0x800;
		act.looping2 = w0 & 0x1000;
		act.flag20 = w0 & 0x2000;
		act.flag40 = w0 & 0x4000;
		act.hanging = w0 & 0x8000;
		act.repeat = w1 & 0xf;
		act.header = w1;
		if (!act.frames || at + 4 + qint64(act.frames) * 8 * 6 > size)
			continue;
		for (int dir = 0; dir < 8; dir++)
			for (int i = 0; i < act.frames; i++)
			{
				const qint64 p = at + 4 + (qint64(dir) * act.frames + i) * 6;
				const uint16_t u0 = rd16(data_, p), u1 = rd16(data_, p + 2), u2 = rd16(data_, p + 4);
				AnimStep s;
				s.frame = u0 & 0x7ff;
				s.special = u0 & 0x800;
				s.flagsHi = u0 >> 12;
				s.deltaZ = int8_t(u1 & 0xff);
				s.sfx = u1 >> 8;
				s.deltaDir = sext(u2 & 0x1ff, 9);
				s.onGround = u2 & 0x200;
				s.attackRange = (u2 >> 10) & 7;
				s.flipped = u2 & 0x2000;
				s.callUsecode = u2 & 0x4000;
				s.flag80 = u2 & 0x8000;
				act.steps[dir] << s;
			}
		out << act;
	}
	return out;
}

QString animActionName(int action)
{
	switch (action)
	{
	case 0: return QStringLiteral("walk");
	case 1: return QStringLiteral("run");
	case 2: return QStringLiteral("stand");
	case 3: return QStringLiteral("jump_up");
	case 4: return QStringLiteral("stand_up");
	case 5: return QStringLiteral("draw_weapon");
	case 6: return QStringLiteral("sheath_weapon");
	case 7: return QStringLiteral("attack");
	case 8: return QStringLiteral("advance");
	case 9: return QStringLiteral("retreat");
	case 10: return QStringLiteral("running_leap");
	case 11: return QStringLiteral("shake_head");
	case 12: return QStringLiteral("step");
	case 13: return QStringLiteral("stumble_back");
	case 14: return QStringLiteral("die");
	case 15: return QStringLiteral("combat_stand");
	case 16: return QStringLiteral("land");
	case 17: return QStringLiteral("jump");
	case 18: return QStringLiteral("airwalk_jump");
	case 19: case 20: case 21: case 22: case 23: case 24: case 25: case 26:
		return QStringLiteral("climb%1").arg(16 + (action - 19) * 8);
	case 27: case 28: case 29: case 30: case 31:
		return QStringLiteral("cast%1").arg(action - 26);
	case 32: return QStringLiteral("look_left");
	case 33: return QStringLiteral("look_right");
	case 34: return QStringLiteral("kneel_down");
	case 35: return QStringLiteral("kneel");
	case 42: return QStringLiteral("edge_balance");
	case 44: return QStringLiteral("fall_back");
	case 45: return QStringLiteral("hang");
	case 46: return QStringLiteral("climb_up");
	case 47: return QStringLiteral("fidget1");
	case 48: return QStringLiteral("fidget2");
	case 49: return QStringLiteral("kneel2");
	case 50: return QStringLiteral("kneel_up");
	case 51: return QStringLiteral("sit_down");
	case 52: return QStringLiteral("sit_up");
	case 53: return QStringLiteral("talk");
	case 55: return QStringLiteral("work");
	case 56: return QStringLiteral("drown");
	case 57: return QStringLiteral("burn");
	case 58: return QStringLiteral("kick");
	case 59: return QStringLiteral("block_start");
	case 60: return QStringLiteral("block_end");
	}
	return QStringLiteral("anim%1").arg(action);
}
