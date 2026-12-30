#include "data/debugpoint.h"

#include <QHash>
#include <QObject>
#include <QRegularExpression>
#include <QStringList>

#include "data/language.h"

enum { MostLogged = 8, LongestText = 255 };

QByteArray DebugPlace::line() const
{
	static const char *const kinds[] = {"none", "local", "string", "flag", "item"};
	return QByteArray(kinds[kind]) + ' ' + QByteArray::number(a) + ' ' + QByteArray::number(b);
}

const QStringList &DebugPlace::fields()
{
	static const QStringList names{QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("z"), QStringLiteral("shape"), QStringLiteral("frame"),
		QStringLiteral("status"), QStringLiteral("quality"), QStringLiteral("npc"), QStringLiteral("map")};
	return names;
}

DebugPlace DebugPlace::of(const UcPlaces::Variable &v)
{
	const QString type = v.type.startsWith(QLatin1String("own ")) ? v.type.mid(4) : v.type;
	if (type == QLatin1String("string"))
		return {String, v.offset, 0};
	if (type == QLatin1String("byte"))
		return {Local, v.offset, 1};
	if (type == QLatin1String("int"))
		return {Local, v.offset, 2};
	if (type == QLatin1String("long"))
		return {Local, v.offset, 4};
	return {};
}

DebugPlace DebugPlace::parse(const QString &text, const UcPlaces::Routine *routine, QString *why)
{
	static const QRegularExpression flag(QStringLiteral("^flag\\s*\\[\\s*(\\d+)\\s*(?::\\s*(\\d+)\\s*)?\\]$"));
	static const QRegularExpression item(QStringLiteral("^item\\s*(?:\\[\\s*(\\d+)\\s*\\])?\\s*\\.\\s*(\\w+)$"));
	const QString t = text.trimmed();
	if (const auto m = flag.match(t); m.hasMatch())
	{
		const int bit = m.captured(1).toInt(), width = m.captured(2).isEmpty() ? 1 : m.captured(2).toInt();
		if (width >= 1 && width <= 16 && bit >= 0 && bit + width <= 8192)
			return {Flag, bit, width};
		*why = QObject::tr("There is no such flag: %1.").arg(t);
		return {};
	}
	if (const auto m = item.match(t); m.hasMatch())
	{
		const int field = int(fields().indexOf(m.captured(2))), slot = m.captured(1).toInt();
		if (field >= 0 && slot < 9216 && (slot > 0 || m.captured(1).isEmpty()))
			return {Item, slot, field};
		*why = field < 0 ? QObject::tr("An item has no %1. It has %2.").arg(m.captured(2), fields().join(QStringLiteral(", ")))
			: QObject::tr("There is no item %1.").arg(m.captured(1));
		return {};
	}
	if (routine)
		for (const UcPlaces::Variable &v : routine->variables)
			if (v.name == t || v.place == t)
			{
				const DebugPlace p = of(v);
				if (p.kind == None)
					*why = QObject::tr("%1 is a list or a row of bytes, which cannot be compared or written down.").arg(t);
				return p;
			}
	*why = t.isEmpty() ? QObject::tr("Something is missing.") : routine
		? QObject::tr("%1 is no variable of this routine, flag[12] or item.quality.").arg(t)
		: QObject::tr("%1 is not of the form flag[12], item.quality or item[300].frame.").arg(t);
	return {};
}

QByteArray DebugPoint::toGame(const QString &text, bool *ok)
{
	static const QHash<QChar, char> letters = [] {
		QHash<QChar, char> all;
		for (int b = 255; b >= 32; b--)
			all.insert(Language::fromCp437(QByteArray(1, char(b))).at(0), char(b));
		return all;
	}();
	QByteArray out;
	*ok = true;
	for (const QChar c : text)
	{
		*ok = *ok && letters.contains(c);
		out += letters.value(c, '?');
	}
	return out;
}

bool DebugPoint::value(const QString &text, const DebugPlace &of, QByteArray *out, QString *why)
{
	const QString t = text.trimmed();
	bool ok = false;
	if (of.kind == DebugPlace::String)
	{
		if (t.size() < 2 || !t.startsWith(QLatin1Char('"')) || !t.endsWith(QLatin1Char('"')))
		{
			*why = QObject::tr("A text is written between \"quotes\".");
			return false;
		}
		QString s;
		for (int i = 1; i < t.size() - 1; i++)
		{
			if (t[i] == QLatin1Char('\\') && i + 1 < t.size() - 1)
				i++;
			s += t[i];
		}
		*out = toGame(s, &ok);
		if (!ok)
			*why = QObject::tr("The game's letters do not have all of these.");
		else if (out->size() > LongestText)
			*why = QObject::tr("The text is longer than %1 letters.").arg(int(LongestText));
		return ok && out->size() <= LongestText;
	}
	const qlonglong n = t.toLongLong(&ok, t.startsWith(QLatin1String("0x")) || t.startsWith(QLatin1String("-0x")) ? 16 : 10);
	if (!ok || n < -2147483648LL || n > 4294967295LL)
	{
		*why = QObject::tr("%1 is not a number.").arg(t.isEmpty() ? QStringLiteral("\"\"") : t);
		return false;
	}
	*out = QByteArray::number(n);
	return true;
}

bool DebugPoint::condition(const QString &text, const UcPlaces::Routine *routine, QByteArray *out, QString *why)
{
	out->clear();
	if (text.trimmed().isEmpty())
		return true;
	static const QRegularExpression whole(QStringLiteral("^([^=!<>\"]+)(?:(==|!=|<=|>=|<|>|=)(.*))?$"));
	const auto m = whole.match(text.trimmed());
	if (!m.hasMatch())
	{
		*why = QObject::tr("Write it as local_4 == 3, flag[12] != 0 or item.quality > 5.");
		return false;
	}
	const DebugPlace p = DebugPlace::parse(m.captured(1), routine, why);
	if (p.kind == DebugPlace::None)
		return false;
	QString op = m.captured(2), with = m.captured(3);
	if (op.isEmpty())
	{
		op = QStringLiteral("!=");
		with = p.kind == DebugPlace::String ? QStringLiteral("\"\"") : QStringLiteral("0");
	}
	if (op == QLatin1String("="))
		op = QStringLiteral("==");
	QByteArray v;
	if (!value(with, p, &v, why))
		return false;
	*out = p.line() + ' ' + op.toLatin1() + ' ' + v;
	return true;
}

bool DebugPoint::list(const QString &text, const UcPlaces::Routine *routine, QList<QByteArray> *out, QStringList *names, QString *why)
{
	out->clear();
	names->clear();
	if (text.trimmed().isEmpty())
		return true;
	for (const QString &one : text.split(QLatin1Char(',')))
	{
		const DebugPlace p = DebugPlace::parse(one, routine, why);
		if (p.kind == DebugPlace::None)
			return false;
		*out << p.line();
		*names << one.trimmed();
	}
	if (out->size() > MostLogged)
		*why = QObject::tr("%1 values at most.").arg(int(MostLogged));
	return out->size() <= MostLogged;
}
