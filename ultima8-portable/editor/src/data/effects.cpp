#include "data/effects.h"

QStringList Effects::names(const QByteArray &record0)
{
	QStringList out;
	for (int i = 0; i < Places; i++)
	{
		const QByteArray n = i ? record0.mid(i * NameBytes, NameBytes) : QByteArray();
		out << QString::fromLatin1(n.constData(), qsizetype(qstrnlen(n.constData(), size_t(n.size())))).trimmed();
	}
	return out;
}
