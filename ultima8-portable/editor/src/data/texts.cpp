#include "data/texts.h"

#include <QObject>

#include "data/language.h"
#include "data/scene.h"
#include "data/uccomp.h"
#include "data/ucnotes.h"
#include "data/usecode.h"
#include "data/world.h"

namespace Texts
{

static bool fail(QString *error, const QString &why)
{
	if (error)
		*error = why;
	return false;
}

QString Text::shown() const { return Language::fromCp437(bytes); }

QVector<Text> all(const Usecode &u)
{
	const QHash<int, QVector<QByteArray>> strings = Language::usecodeStrings(u.file(), nullptr);
	QList<int> classes = strings.keys();
	std::sort(classes.begin(), classes.end());
	QVector<Text> out;
	for (int c : classes)
	{
		QHash<QByteArray, int> at;
		for (const QByteArray &s : strings[c])
		{
			if (s.isEmpty())
				continue;	// a script's "no answer"
			if (!at.contains(s))
			{
				at.insert(s, int(out.size()));
				out << Text{c, s, 0};
			}
			out[at[s]].times++;
		}
	}
	return out;
}

bool change(const World &w, const QHash<int, QHash<QByteArray, QString>> &to, QByteArray *file, UcNotes *after, QString *error)
{
	const Usecode &u = w.usecode();
	QHash<int, QVector<QByteArray>> strings = Language::usecodeStrings(u.file(), error), given;
	if (strings.isEmpty())
		return false;
	for (auto c = to.cbegin(); c != to.cend(); ++c)
	{
		if (w.ucNotes().scenes().contains(c.key()))
			return fail(error, QObject::tr("Class %1 is a scene: change what is said in Scenes.").arg(c.key()));
		QVector<QByteArray> mine = strings.value(c.key());
		QHash<QByteArray, int> times;
		for (const QByteArray &s : mine)
			times[s]++;
		QHash<QByteArray, QByteArray> now;
		for (auto t = c->cbegin(); t != c->cend(); ++t)
		{
			QString why;
			const QByteArray bytes = Language::encode(t.value(), Scenes::knownLetters(), false, &why);
			if (!why.isEmpty())
				return fail(error, why);
			if (bytes.isEmpty())
				return fail(error, QObject::tr("A text cannot be empty: scripts take that for no answer. A space says nothing."));
			if (bytes.size() > Uccomp::MaxText && bytes.size() > t.key().size())
				return fail(error, QObject::tr("The text has %1 characters, and the game takes %2 at once.").arg(bytes.size()).arg(int(Uccomp::MaxText)));
			// Two questions with one text would be one to the script.
			if (bytes != t.key() && times.value(t.key()) > 1 && (times.value(bytes) > 1 || now.values().contains(bytes)))
				return fail(error, QObject::tr("\"%1\" is in class %2 already, and its script would take the two for one.").arg(t.value()).arg(c.key()));
			now.insert(t.key(), bytes);
		}
		for (QByteArray &s : mine)
			s = now.value(s, s);
		if (mine != strings.value(c.key()))
			given.insert(c.key(), mine);
	}
	*after = w.ucNotes();
	*file = u.file();
	if (given.isEmpty())
		return true;
	*file = Language::rebuildUsecode(u.file(), given, error);
	Usecode made;
	if (file->isEmpty() || !made.setData(*file, error))
		return false;
	for (auto c = given.cbegin(); c != given.cend(); ++c)
		*after = after->moved(u, made, c.key());
	return true;
}

}
