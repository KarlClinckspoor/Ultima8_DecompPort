#include "data/gamenames.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>

void GameNames::set(QMap<int, QString> &names, int number, const QString &name)
{
	if (name.trimmed().isEmpty())
		names.remove(number);
	else
		names.insert(number, name.trimmed());
}

void GameNames::setFlag(int bit, int width, const Flag &flag)
{
	const Flag f{flag.name.trimmed(), flag.notes.trimmed()};
	if (f == Flag())
		flags.remove({bit, width});
	else
		flags.insert({bit, width}, f);
}

QByteArray GameNames::toJson() const
{
	QJsonObject m, s, f;
	for (auto i = maps.begin(); i != maps.end(); ++i)
		m[QString::number(i.key())] = i.value();
	for (auto i = shapes.begin(); i != shapes.end(); ++i)
		s[QString::number(i.key())] = i.value();
	for (auto i = flags.begin(); i != flags.end(); ++i)
	{
		QJsonObject o;
		if (!i->name.isEmpty())
			o["name"] = i->name;
		if (!i->notes.isEmpty())
			o["notes"] = i->notes;
		f[QStringLiteral("%1.%2").arg(i.key().first).arg(i.key().second)] = o;
	}
	return QJsonDocument(QJsonObject{{"version", 1}, {"maps", m}, {"shapes", s}, {"flags", f}}).toJson();
}

bool GameNames::fromJson(const QByteArray &bytes, QString *error)
{
	QJsonParseError e;
	const QJsonObject all = QJsonDocument::fromJson(bytes, &e).object();
	if (all["version"].toInt() != 1)
	{
		if (error)
			*error = e.error != QJsonParseError::NoError ? e.errorString() : QStringLiteral("it is not a names file of this version");
		return false;
	}
	*this = GameNames();
	const QJsonObject m = all["maps"].toObject(), s = all["shapes"].toObject(), f = all["flags"].toObject();
	for (auto i = m.begin(); i != m.end(); ++i)
		setMap(i.key().toInt(), i.value().toString());
	for (auto i = s.begin(); i != s.end(); ++i)
		setShape(i.key().toInt(), i.value().toString());
	for (auto i = f.begin(); i != f.end(); ++i)
	{
		const QStringList at = i.key().split('.');
		if (at.size() == 2)
			setFlag(at[0].toInt(), at[1].toInt(), {i.value().toObject()["name"].toString(), i.value().toObject()["notes"].toString()});
	}
	return true;
}
