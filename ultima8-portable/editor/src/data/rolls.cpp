#include "data/rolls.h"

#include <QObject>

#include "data/language.h"

namespace Rolls
{

// Its size is a 16-bit number with a sign.
enum { MostBytes = 0x7fff };

QByteArray scrambled(QByteArray bytes)
{
	uint8_t key = 0, a = 0xff, b = 0xe0, c = 0xaa;
	for (qsizetype i = 0; i < bytes.size(); i++)
	{
		key = uint8_t(key + i);
		bytes[i] = char(uint8_t(bytes[i]) ^ key);
		key ^= a;
		a = uint8_t(a + b);
		b = uint8_t(b * c);
		c ^= a;
		c++;
	}
	return bytes;
}

QString text(const QByteArray &file)
{
	QByteArray plain = scrambled(file);
	// The first @ that begins a part ends it all.
	qsizetype end = plain.startsWith('@') ? 0 : plain.indexOf(QByteArray("\0@", 2));
	plain = plain.left(end < 0 ? plain.size() : end);
	return Language::fromCp437(plain.replace('\0', '\n'));
}

QByteArray file(const QString &text, const QHash<QChar, uint8_t> &letters, QString *error)
{
	QByteArray plain;
	for (const QString &line : text.split(QLatin1Char('\n')))
	{
		if (line.startsWith(QLatin1Char('@')))
		{
			*error = QObject::tr("A line cannot begin with @: it ends the text.");
			return QByteArray();
		}
		QString why;
		const QByteArray bytes = line.isEmpty() ? QByteArray() : Language::encode(line, letters, false, &why);
		if (!why.isEmpty())
		{
			*error = why;
			return QByteArray();
		}
		plain += bytes + '\0';
	}
	plain += '@';
	if (plain.size() > MostBytes)
	{
		*error = QObject::tr("The text has %1 characters, and the game reads %2.").arg(plain.size()).arg(int(MostBytes));
		return QByteArray();
	}
	return scrambled(plain);
}

QString problem(const QByteArray &file)
{
	if (file.size() > MostBytes)
		return QObject::tr("it has %1 characters, and the game reads %2").arg(file.size()).arg(int(MostBytes));
	const QByteArray plain = scrambled(file);
	return plain.startsWith('@') || plain.contains(QByteArray("\0@", 2)) ? QString() : QObject::tr("it has no end: the game would read on past it");
}

}
