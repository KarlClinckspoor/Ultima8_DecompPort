#include "data/stoppedscript.h"

#include <QStringList>
#include <QtEndian>

#include "data/language.h"

enum { StackBytes = 200, HeapBytes = 20000, FlagBytes = 1024 };

bool StoppedScript::read(const QByteArray &data)
{
	*this = StoppedScript();
	const int head = int(data.indexOf("\n\n"));
	if (!data.startsWith("stopped ") || head < 0 || data.size() < head + 2 + StackBytes + HeapBytes)
		return false;
	for (const QByteArray &line : data.left(head).split('\n'))
	{
		const QList<QByteArray> v = line.split(' ');
		if (v[0] == "stopped" && v.size() == 4)
		{
			why = QString::fromLatin1(v[1]);
			pid = v[2].toInt();
			item = v[3].toInt();
		}
		else if (v[0] == "stack" && v.size() == 3)
		{
			base_ = v[1].toUInt();
			sp_ = v[2].toInt();
		}
		else if (v[0] == "point" && v.size() == 2)
			point = v[1].toInt();
		else if (v[0] == "old")
			old = Language::fromCp437(line.mid(4));
		else if (v[0] == "new")
			now = Language::fromCp437(line.mid(4));
		else if (v[0] == "by" && v.size() == 2)
			byEngine = true;
		else if (v[0] == "by" && v.size() == 4)
			by = {v[1].toInt(), v[2].toInt(), 0};
		else if (v[0] == "item")
			for (int k = 1; k < v.size(); k++)
				fields_ << v[k].toInt();
		else if (v[0] == "at" && v.size() == 4)
			frames << Frame{v[1].toInt(), v[2].toInt(), v[3].toInt()};
	}
	stack_ = data.mid(head + 2, StackBytes);
	heap_ = data.mid(head + 2 + StackBytes, HeapBytes);
	flags_ = data.mid(head + 2 + StackBytes + HeapBytes, FlagBytes);
	return !frames.isEmpty();
}

int StoppedScript::word(int at) const
{
	return at >= 0 && at + 2 <= heap_.size() ? qFromLittleEndian<quint16>(heap_.constData() + at) : 0;
}

QString StoppedScript::string(int handle) const
{
	if (handle <= 0 || handle >= heap_.size())
		return QStringLiteral("\"\"");
	const int end = int(heap_.indexOf('\0', handle));
	QString s = Language::fromCp437(heap_.mid(handle, end < 0 ? -1 : end - handle));
	return QLatin1Char('"') + s.replace(QLatin1Char('\\'), QLatin1String("\\\\")).replace(QLatin1Char('"'), QLatin1String("\\\"")) + QLatin1Char('"');
}

QVector<StoppedScript::Value> StoppedScript::values(int frame, const QVector<UcPlaces::Variable> &variables) const
{
	QVector<Value> out;
	if (frame < 0 || frame >= frames.size())
		return out;
	const int bp = frames[frame].bp;
	for (const UcPlaces::Variable &var : variables)
	{
		Value v;
		v.name = var.name;
		v.type = var.type;
		v.place = DebugPlace::of(var);
		QString type = var.type;
		if (type.startsWith(QLatin1String("own")))
			type = type.section(QLatin1Char(' '), 1);
		const int count = type.contains(QLatin1Char('<')) ? type.section(QLatin1Char('<'), 1).chopped(1).toInt() : 0;
		const int size = type.startsWith(QLatin1String("bytes")) ? count : type == QLatin1String("byte") ? 1 : type == QLatin1String("long") ? 4 : 2;
		const int at = bp + var.offset;
		if (at < 0 || at + size > stack_.size())
		{
			v.text = QObject::tr("(outside the stack)");
			v.place = DebugPlace();
			out << v;
			continue;
		}
		const char *p = stack_.constData() + at;
		const int handle = size >= 2 ? qFromLittleEndian<quint16>(p) : 0;
		if (type == QLatin1String("string"))
			v.text = string(handle);
		else if (type == QLatin1String("strings") || type.startsWith(QLatin1String("list")))
		{
			QStringList each;
			// A handle that is none of a list leads anywhere: so many and no more.
			for (int node = handle; node > 0 && node < heap_.size() && each.size() < 200; node = word(node))
				each << (type == QLatin1String("strings") ? string(word(node + 2))
					: count == 4 && node + 6 <= heap_.size() ? QString::number(qFromLittleEndian<qint32>(heap_.constData() + node + 2))
					: count == 2 ? QString::number(qint16(word(node + 2))) : QString::fromLatin1(heap_.mid(node + 2, count).toHex(' ')));
			v.text = QStringLiteral("[%1]").arg(each.join(QStringLiteral(", ")));
		}
		else if (type.startsWith(QLatin1String("bytes")))
			v.text = QString::fromLatin1(QByteArray(p, size).toHex(' '));
		else if (size == 1)
			v.text = QString::number(qint8(*p));
		else if (size == 2)
			v.text = QString::number(qFromLittleEndian<qint16>(p));
		else
		{
			const quint32 n = qFromLittleEndian<quint32>(p);
			v.text = QString::number(qint32(n));
			if (n >= base_ && n + 2 <= base_ + StackBytes && base_)
			{
				v.pointsAt = qFromLittleEndian<quint16>(stack_.constData() + (n - base_));
				v.text = QObject::tr("points at %1").arg(v.pointsAt);
				v.place = DebugPlace();
			}
		}
		out << v;
	}
	return out;
}

QVector<StoppedScript::Value> StoppedScript::itemFields() const
{
	QVector<Value> out;
	for (int k = 0; k < fields_.size() && k < DebugPlace::fields().size(); k++)
	{
		Value v;
		v.name = QStringLiteral("item.") + DebugPlace::fields()[k];
		v.text = QString::number(fields_[k]);
		v.place = {DebugPlace::Item, 0, k};
		out << v;
	}
	return out;
}

StoppedScript::Value StoppedScript::flag(int bit, int width) const
{
	Value v;
	int n = 0;
	for (int k = width - 1; k >= 0; k--)
		n = n << 1 | ((bit + k) / 8 < flags_.size() ? uint8_t(flags_[(bit + k) / 8]) >> ((bit + k) & 7) & 1 : 0);
	v.name = width == 1 ? QStringLiteral("flag[%1]").arg(bit) : QStringLiteral("flag[%1:%2]").arg(bit).arg(width);
	v.text = QString::number(n);
	v.place = {DebugPlace::Flag, bit, width};
	return v;
}
