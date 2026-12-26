// A shape's frames, to look at, paint, import from and export to PNG images, and write back to
// U8SHAPES.FLX. Each frame is checked as it changes against what the game can draw
// (Sprites::check): what cannot be written stops Apply, what may look wrong is a warning.
#pragma once

#include <QDialog>
#include <QVector>

#include "data/shapes.h"

class Editor;
class QLabel;
class QPushButton;
class QListWidget;
class QSpinBox;
class QCheckBox;
class QButtonGroup;
class World;

// The frame being painted, magnified, with its hot spot and the shape's box.
class SpriteCanvas : public QWidget
{
	Q_OBJECT

public:
	enum Tool { Pencil, Eraser, Picker, Fill, HotSpot };

	SpriteCanvas(const Palette &palette, QWidget *parent = nullptr);
	void setFrame(Frame *frame, const TypeInfo &type);
	void setTool(Tool t) { tool_ = t; }
	void setColor(int index) { color_ = index; }
	int color() const { return color_; }
	void setZoom(int zoom);
	int zoom() const { return zoom_; }
	void setShowBox(bool on) { showBox_ = on; update(); }
	QSize sizeHint() const override;

signals:
	void changed();
	void colorPicked(int index);

protected:
	void paintEvent(QPaintEvent *) override;
	void mousePressEvent(QMouseEvent *) override;
	void mouseMoveEvent(QMouseEvent *) override;
	void mouseReleaseEvent(QMouseEvent *) override;
	void wheelEvent(QWheelEvent *) override;

private:
	QPoint pixelAt(QPointF widget) const;
	QPointF origin() const;
	void apply(QPoint pixel, bool first);

	const Palette &palette_;
	Frame *frame_ = nullptr;
	TypeInfo type_;
	Tool tool_ = Pencil;
	int color_ = 15;
	int zoom_ = 6;
	bool showBox_ = true;
	bool painting_ = false;
};

// The 256 palette colours; a click chooses one.
class PaletteGrid : public QWidget
{
	Q_OBJECT

public:
	PaletteGrid(const Palette &palette, QWidget *parent = nullptr);
	void setCurrent(int index);
	QSize sizeHint() const override { return QSize(16 * 13, 16 * 13); }

signals:
	void chosen(int index);

protected:
	void paintEvent(QPaintEvent *) override;
	void mousePressEvent(QMouseEvent *) override;

private:
	const Palette &palette_;
	int current_ = 15;
};

class SpriteEditor : public QDialog
{
	Q_OBJECT

public:
	SpriteEditor(const World &world, Editor *editor, int shape, int frame, QWidget *parent = nullptr)
		: SpriteEditor(world, editor, QString(), shape, frame, parent) {}
	// Pictures that are no shape: a record of one of World::mediaPaths, or the file itself when it is no flex file.
	SpriteEditor(const World &world, Editor *editor, const QString &file, int record, int frame, QWidget *parent = nullptr);
	// For tests and scripts.
	const QVector<Frame> &frames() const { return frames_; }
	bool importImages(const QStringList &paths, QString *error);
	bool exportImages(const QString &basePath, QString *error) const;
	// Writes the frames to the target shape, as a step to undo; false when they cannot be written.
	bool apply();
	void setTarget(int shape);

protected:
	void reject() override;

private:
	void showFrame(int index);
	void fillFrameList();
	void frameEdited();
	void updateChecks();
	void resizeFrame(int width, int height);
	QByteArray recordIn(const QByteArray &file) const;
	QByteArray encoded(QString *error) const;	// of a file's record
	QString name() const;
	TypeInfo typeShown() const;

	const World &world_;
	Editor *editor_;
	QString file_;		// empty: a shape
	int shape_;		// or the record
	QVector<Frame> first_;	// a file's record as it was
	QVector<Frame> frames_;
	int current_ = 0;
	bool dirty_ = false;
	bool filling_ = false;
	SpriteCanvas *canvas_;
	PaletteGrid *palette_;
	QListWidget *frameList_;
	QSpinBox *width_, *height_, *xoff_, *yoff_, *target_, *zoom_;
	QLabel *checks_;
	QLabel *colorLabel_;
	QPushButton *apply_;
};
