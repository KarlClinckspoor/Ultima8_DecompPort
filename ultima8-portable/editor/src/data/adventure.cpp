#include "data/adventure.h"

#include <QObject>
#include <QRegularExpression>

#include "data/ucdecomp.h"
#include "data/uclink.h"
#include "data/ucnotes.h"
#include "data/usecode.h"
#include "data/world.h"

static bool fail(QString *error, const QString &why)
{
	if (error)
		*error = why;
	return false;
}

// Another class that calls into this one; -1 for none. at 0x80, its first routine, can be let pass.
static int calledBy(const Usecode &u, int classId, bool butFirst)
{
	for (int k = 0; k < u.classCount(); k++)
		if (k != classId && u.hasClass(k))
			for (const Uclink::Reference &r : Uclink::references(u.record(k)))
				if (r.classId == classId && !(butFirst && r.offset == 0x80))
					return k;
	return -1;
}

// The class with only this in it.
static bool classOf(const World &w, int classId, const QString &name, const QString &routine, QByteArray *file, UcNotes *after, QString *error)
{
	const Usecode &u = w.usecode();
	Usecode blank;
	const QByteArray empty = Uclink::blankClass(u, classId, name, error);
	if (empty.isEmpty() || !blank.setData(empty, error))
		return false;
	Uclink::Result r;
	QVector<Uclink::Problem> problems;
	if (!Uclink::apply(blank, classId, QStringLiteral("class %1 %2\n\n%3").arg(classId).arg(name, routine), &r, &problems))
		return fail(error, problems.isEmpty() ? QObject::tr("The script could not be made.") : problems.first().text);
	*file = r.file;
	*after = w.ucNotes();
	after->forget(classId);
	return true;
}

// The order counts: the script leaves its egg first, so that it goes on when the map does; the view is put on
// the Avatar before they go, or it stays behind; and the game began with the player's hands off.
static QString firstSource(const Adventure::Start &at)
{
	return QStringLiteral("routine hatch {\n"
		"    set_process_info(1, 0);\n"
		"    Camera::setCenterOn(1);\n"
		"    Npc::teleport(&(1), %1, %2, %3, %4);\n"
		"    setAvatarInStasis(0);\n"
		"    return;\n"
		"}\n").arg(at.x).arg(at.y).arg(at.z).arg(at.map);
}

Adventure::Start Adventure::start(const World &w)
{
	Start out;
	const Usecode &u = w.usecode();
	QVector<Ucdecomp::Routine> routines;
	if (!u.hasClass(FirstClass) || !Ucdecomp::decompile(u.record(FirstClass), FirstClass, &routines, nullptr) || routines.size() != 1)
		return out;
	const QString n = QStringLiteral("(0x[0-9a-fA-F]+|\\d+)");
	static const QRegularExpression form(QStringLiteral("set_process_info\\(1, 0\\);\\s*Camera::setCenterOn\\(1\\);\\s*Npc::teleport\\(&\\(1\\), %1, %1, %1, %1\\);"
		"\\s*setAvatarInStasis\\(0\\);\\s*return;").arg(n));
	const QRegularExpressionMatch m = form.match(routines.first().text);
	if (!m.hasMatch())
		return out;
	out.x = m.captured(1).toInt(nullptr, 0);
	out.y = m.captured(2).toInt(nullptr, 0);
	out.z = m.captured(3).toInt(nullptr, 0);
	out.map = m.captured(4).toInt(nullptr, 0);
	return out;
}

bool Adventure::startHere(const World &w, const Start &at, QByteArray *file, UcNotes *after, QString *error)
{
	if (at.map < 1 || at.map > 254)
		return fail(error, QObject::tr("The game cannot begin on map %1.").arg(at.map));
	if (const int k = calledBy(w.usecode(), FirstClass, true); k >= 0)
		return fail(error, QObject::tr("Class %1 calls a routine of FIRST, the script the game begins with, so it cannot be written anew.").arg(k));
	return classOf(w, FirstClass, QStringLiteral("FIRST"), firstSource(at), file, after, error);
}

int Adventure::startEgg(const World &w)
{
	const int map = w.openMap() > 0 ? w.openMap() : int(StartMap);
	const auto &items = w.map(map).items;
	for (size_t i = 0; i < items.size(); i++)
		if (items[i].onMap() && items[i].quality == StartEgg && w.shapes().type(items[i].shape).family == FamilyUsecodeEgg)
			return int(i);
	return -1;
}

bool Adventure::newPerson(const World &w, int n, const QString &name, QByteArray *file, UcNotes *after, QString *error)
{
	const Usecode &u = w.usecode();
	const int classId = NpcClassBase + n;
	if (u.hasClass(classId))
		return fail(error, QObject::tr("Class %1 has a script already.").arg(classId));
	QString letters;
	for (const QChar c : name.normalized(QString::NormalizationForm_D).toUpper())
		if ((c >= QLatin1Char('A') && c <= QLatin1Char('Z')) || (!letters.isEmpty() && c >= QLatin1Char('0') && c <= QLatin1Char('9')))
			letters += c;
	if (letters.isEmpty())
		letters = QStringLiteral("PERSON");
	QString own = letters.left(8);
	for (int k = 2; !Uclink::whyNotName(u, classId, own).isEmpty() && k < 1000; k++)
		own = letters.left(8 - int(QString::number(k).size())) + QString::number(k);
	QString said = name;
	for (const QChar c : said)
		if (c == QLatin1Char('"') || c == QLatin1Char('\\') || c < QLatin1Char(' ') || c.unicode() > 0x7e)
			return fail(error, QObject::tr("The name can have letters, digits and signs of English, but no quote mark or backslash."));
	return classOf(w, classId, own, QStringLiteral("routine look {\n"
		"    long arg_6;\n"
		"    set_process_info(0x208, *arg_6);\n"
		"    exclusive();\n"
		"    await Item::bark(arg_6, (ptr)\"%1\");\n"
		"    return;\n"
		"}\n").arg(said), file, after, error);
}

bool Adventure::noPerson(const World &w, int n, QByteArray *file, UcNotes *after, QString *error)
{
	const int classId = NpcClassBase + n;
	if (const int k = calledBy(w.usecode(), classId, false); k >= 0)
		return fail(error, QObject::tr("Class %1 calls this one.").arg(k));
	*file = Uclink::blankClass(w.usecode(), classId, QString(), error);
	*after = w.ucNotes();
	after->forget(classId);
	return !file->isEmpty();
}
