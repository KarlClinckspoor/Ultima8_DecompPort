#include "data/ucexport.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QObject>

#include "data/ucasm.h"
#include "data/ucdecomp.h"
#include "data/ucgen.h"
#include "data/ucode.h"
#include "data/usecode.h"

namespace Ucexport
{

static QJsonObject classObject(const Usecode &u, int k, Stats *stats)
{
	const QByteArray record = u.record(k);
	const QByteArray code = record.mid(12);
	QJsonObject c;
	c["id"] = k;
	c["name"] = u.className(k);
	if (k >= UsecodeEggClassBase)
	{
		c["kind"] = QStringLiteral("egg");
		c["number"] = k - UsecodeEggClassBase;
	}
	else if (k >= NpcClassBase)
	{
		c["kind"] = QStringLiteral("npc");
		c["number"] = k - NpcClassBase;
	}
	else
	{
		c["kind"] = QStringLiteral("shape");
		c["number"] = k;
	}
	c["size"] = int(record.size());
	c["record"] = QString::fromLatin1(record.toBase64());

	QJsonArray events;
	for (int e = 0; e < 32; e++)
		if (const int off = u.eventOffset(k, e))
		{
			QJsonObject ev;
			ev["event"] = e;
			const QString name = Ucode::eventName(e);
			ev["name"] = name.isEmpty() ? QStringLiteral("event %1").arg(e) : name;
			ev["offset"] = off;
			events.append(ev);
		}
	c["events"] = events;

	QString error;
	const QString assembly = Ucasm::print(record, k, &u, &error);
	if (assembly.isEmpty())
		c["assemblyError"] = error;
	else
		c["assembly"] = assembly;

	QVector<Ucdecomp::Routine> routines;
	error.clear();
	if (!Ucdecomp::decompile(record, k, &routines, &error))
	{
		c["routinesError"] = error;
		return c;
	}
	QJsonArray list;
	for (const Ucdecomp::Routine &r : routines)
	{
		QJsonObject o;
		o["name"] = r.name;
		o["start"] = r.start;
		o["end"] = r.end;
		o["lifted"] = r.lifted;
		if (r.hasFrame)
			o["frame"] = r.frame;
		stats->routines++;
		if (r.lifted)
		{
			stats->lifted++;
			QString gerr;
			const bool same = Ucgen::generate(r.tree, r.hasFrame, r.frame, &gerr) == code.mid(r.start, r.end - r.start);
			o["regenerates"] = same;
			if (same)
				stats->regenerated++;
		}
		else
			o["why"] = r.why;
		o["text"] = r.text;
		list.append(o);
	}
	c["routines"] = list;
	return c;
}

QByteArray toJson(const Usecode &u, Stats *stats, QString *error, const std::function<bool(int, int)> &progress)
{
	Stats local;
	Stats &s = stats ? *stats : local;
	s = Stats();
	QJsonArray classes;
	const int total = u.classCount();
	for (int k = 0; k < total; k++)
	{
		if (u.hasClass(k))
		{
			classes.append(classObject(u, k, &s));
			s.classes++;
		}
		if (progress && !progress(k + 1, total))
		{
			if (error)
				*error = QObject::tr("stopped");
			return QByteArray();
		}
	}
	QJsonObject summary;
	summary["classes"] = s.classes;
	summary["routines"] = s.routines;
	summary["lifted"] = s.lifted;
	summary["regenerated"] = s.regenerated;

	QJsonObject root;
	root["format"] = QStringLiteral("u8edit-usecode");
	root["version"] = 1;
	root["sha1"] = QString::fromLatin1(QCryptographicHash::hash(u.file(), QCryptographicHash::Sha1).toHex());
	root["summary"] = summary;
	root["classes"] = classes;
	return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

}
