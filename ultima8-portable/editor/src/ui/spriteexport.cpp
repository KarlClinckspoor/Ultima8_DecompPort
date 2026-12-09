#include "ui/spriteexport.h"

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QTextStream>

#include <algorithm>
#include <climits>

#include "data/animdat.h"
#include "data/shapes.h"

namespace SpriteExport
{

static QString findFile(const QDir &dir, const QString &name)
{
	for (const QString &entry : dir.entryList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot))
		if (entry.compare(name, Qt::CaseInsensitive) == 0)
			return dir.filePath(entry);
	return QString();
}

// The canvas every view of a shape shares: big enough for any frame either way round, with the
// hot spot at (hx, hy).
struct Canvas
{
	int width = 0, height = 0, hx = 0, hy = 0;
};

static Canvas canvasFor(const Shapes &shapes, int shape)
{
	int left = INT_MAX, top = INT_MAX, right = INT_MIN, bottom = INT_MIN;
	for (int i = 0; i < shapes.frameCount(shape); i++)
	{
		const Frame *f = shapes.frame(shape, i);
		if (!f)
			continue;
		left = std::min({left, f->left(false), f->left(true)});
		right = std::max({right, f->left(false) + f->width - 1, f->left(true) + f->width - 1});
		top = std::min(top, f->top());
		bottom = std::max(bottom, f->top() + f->height - 1);
	}
	Canvas c;
	if (left > right)
		return c;
	c.width = right - left + 1;
	c.height = bottom - top + 1;
	c.hx = -left;
	c.hy = -top;
	return c;
}

static QImage view(const Canvas &c, const Frame *f, bool flip)
{
	QImage img(c.width, c.height, QImage::Format_ARGB32);
	img.fill(0);
	if (!f)
		return img;
	QPainter p(&img);
	p.setCompositionMode(QPainter::CompositionMode_Source);
	p.drawImage(c.hx + f->left(flip), c.hy + f->top(), flip ? f->flipped : f->image);
	return img;
}

// A grid of cells for looking at: a dark background, cells framed, the hot spot a red dot.
static QImage sheet(const Canvas &c, const QVector<QVector<QImage>> &rows, int scale)
{
	int cols = 0;
	for (const auto &r : rows)
		cols = std::max(cols, int(r.size()));
	const int gap = 2, cw = c.width * scale, ch = c.height * scale;
	QImage img(gap + cols * (cw + gap), gap + int(rows.size()) * (ch + gap), QImage::Format_ARGB32);
	img.fill(QColor(30, 30, 36));
	QPainter p(&img);
	for (int y = 0; y < rows.size(); y++)
		for (int x = 0; x < rows[y].size(); x++)
		{
			const QRect cell(gap + x * (cw + gap), gap + y * (ch + gap), cw, ch);
			p.fillRect(cell, QColor(70, 70, 80));
			p.drawImage(cell, rows[y][x]);
			p.fillRect(cell.x() + c.hx * scale, cell.y() + c.hy * scale, scale, scale, Qt::red);
		}
	return img;
}

static bool savePng(const QImage &img, const QString &path, QString *error)
{
	if (img.save(path, "PNG"))
		return true;
	if (error)
		*error = QStringLiteral("Cannot write %1").arg(path);
	return false;
}

static bool writeShape(const Shapes &shapes, const AnimDat &anims, int shape, const QDir &root, const Options &options,
	QTextStream &report, QString *error)
{
	const int nframes = shapes.frameCount(shape);
	const Canvas c = canvasFor(shapes, shape);
	if (!nframes || !c.width)
	{
		if (error)
			*error = QStringLiteral("Shape %1 has no frames").arg(shape);
		return false;
	}
	const QString base = QStringLiteral("shape_%1").arg(shape, 4, 10, QLatin1Char('0'));
	if (!root.mkpath(base + "/frames") || !root.mkpath(base + "/views") || !root.mkpath(base + "/sheets"))
	{
		if (error)
			*error = QStringLiteral("Cannot make folders in %1").arg(root.path());
		return false;
	}
	const QDir dir(root.filePath(base));

	// The stored frames.
	QJsonArray frames;
	QVector<QVector<QImage>> frameRows;
	for (int i = 0; i < nframes; i++)
	{
		const Frame *f = shapes.frame(shape, i);
		QJsonObject o{{"index", i}};
		if (f)
		{
			o["width"] = f->width;
			o["height"] = f->height;
			o["xoff"] = f->xoff;
			o["yoff"] = f->yoff;
			int count = 0;
			for (uint8_t b : f->opaque)
				count += b;
			o["pixels"] = count;
			QImage img = f->image.convertToFormat(QImage::Format_ARGB32);
			if (!savePng(img, dir.filePath(QStringLiteral("frames/%1.png").arg(i, 3, 10, QLatin1Char('0'))), error))
				return false;
		}
		else
			o["missing"] = true;
		frames.append(o);
		if (i % 16 == 0)
			frameRows.append(QVector<QImage>());
		frameRows.last().append(view(c, f, false));
	}
	if (!savePng(sheet(c, frameRows, options.sheetScale), dir.filePath("sheets/frames.png"), error))
		return false;

	// The actions.
	QJsonArray actions;
	int nviews = 0;
	const QVector<AnimAction> list = anims.actions(shape);
	for (const AnimAction &a : list)
	{
		const QString name = QStringLiteral("%1_%2").arg(a.action, 2, 10, QLatin1Char('0')).arg(animActionName(a.action));
		if (!dir.mkpath("views/" + name))
		{
			if (error)
				*error = QStringLiteral("Cannot make %1").arg(dir.filePath("views/" + name));
			return false;
		}
		QJsonArray dirs;
		QVector<QVector<QImage>> rows;
		for (int d = 0; d < 8; d++)
		{
			QJsonArray steps;
			rows.append(QVector<QImage>());
			for (int s = 0; s < a.steps[d].size(); s++)
			{
				const AnimStep &st = a.steps[d][s];
				const QImage img = view(c, shapes.frame(shape, st.frame), st.flipped);
				const QString file = QStringLiteral("views/%1/d%2_s%3.png").arg(name).arg(d).arg(s, 2, 10, QLatin1Char('0'));
				if (!savePng(img, dir.filePath(file), error))
					return false;
				nviews++;
				rows.last().append(img);
				QJsonObject o{{"frame", st.frame}, {"flipped", st.flipped}, {"file", file}, {"deltaDir", st.deltaDir},
					{"deltaZ", st.deltaZ}, {"onGround", st.onGround}, {"sfx", st.sfx}, {"special", st.special},
					{"attackRange", st.attackRange}, {"callUsecode", st.callUsecode}, {"flagsHi", st.flagsHi},
					{"flag80", st.flag80}};
				steps.append(o);
			}
			dirs.append(steps);
		}
		if (!savePng(sheet(c, rows, options.sheetScale), dir.filePath("sheets/" + name + ".png"), error))
			return false;
		actions.append(QJsonObject{{"action", a.action}, {"name", animActionName(a.action)}, {"steps", a.frames},
			{"looping", a.looping}, {"twoStep", a.twoStep}, {"attack", a.attack}, {"unstoppable", a.unstoppable},
			{"looping2", a.looping2}, {"hanging", a.hanging}, {"repeat", a.repeat}, {"headerWord1", a.header},
			{"directions", dirs}});
	}

	const TypeInfo &t = shapes.type(shape);
	QJsonObject doc{
		{"shape", shape},
		{"canvas", QJsonObject{{"width", c.width}, {"height", c.height}, {"hotspotX", c.hx}, {"hotspotY", c.hy}}},
		{"typeflag", QJsonObject{{"xSize", t.xSize}, {"ySize", t.ySize}, {"zSize", t.zSize}, {"worldX", t.worldX()},
			{"worldY", t.worldY()}, {"worldZ", t.worldZ()}, {"family", t.family}, {"animType", t.animType},
			{"solid", t.solid}, {"weight", t.weight}, {"volume", t.volume}}},
		{"projection", QJsonObject{
			{"screenX", "(x - y) / 4"}, {"screenY", "(x + y) / 8 - z"},
			{"note", "World to screen pixels (ui/maprender.cpp, MapRender::toScreen). The hot spot is where the "
				"actor's world point lands. Directions are the game's 0..7, as ANIM.DAT stores them (which "
				"way each faces on screen is still to be measured). A flipped step mirrors the frame about the "
				"hot spot's column."}}},
		{"frames", frames},
		{"actions", actions}};
	QFile jf(dir.filePath("shape.json"));
	if (!jf.open(QIODevice::WriteOnly) || jf.write(QJsonDocument(doc).toJson()) < 0)
	{
		if (error)
			*error = QStringLiteral("Cannot write %1").arg(jf.fileName());
		return false;
	}
	report << "shape " << shape << ": " << nframes << " frames, " << list.size() << " actions, " << nviews
		   << " views, canvas " << c.width << "x" << c.height << " -> " << dir.path() << Qt::endl;
	return true;
}

bool write(const QString &gameDir, const QString &out, const Options &options, QTextStream &report, QString *error)
{
	const QString staticDir = findFile(QDir(gameDir), "STATIC");
	if (staticDir.isEmpty())
	{
		if (error)
			*error = QStringLiteral("No STATIC folder in %1").arg(gameDir);
		return false;
	}
	Shapes shapes;
	if (!shapes.load(staticDir, error))
		return false;
	AnimDat anims;
	const QString animPath = findFile(QDir(staticDir), "ANIM.DAT");
	if (!anims.load(animPath.isEmpty() ? QDir(staticDir).filePath("ANIM.DAT") : animPath, error))
		return false;
	QDir root(out);
	if (!root.mkpath("."))
	{
		if (error)
			*error = QStringLiteral("Cannot make %1").arg(out);
		return false;
	}
	const QVector<int> list = options.shapes.isEmpty() ? QVector<int>{1} : options.shapes;
	for (int shape : list)
		if (!writeShape(shapes, anims, shape, root, options, report, error))
			return false;
	return true;
}

}
