// The Interface tab: the pictures the game's windows, buttons and bars are drawn with (U8GUMPS.FLX), the mouse
// pointer and the letters (U8FONTS.FLX), opened in the sprite window; and where a container's window shows what is
// in it (GUMPAGE.DAT). And the Colours tab: the palette, and how the see-through colours mix with what is under them.
#pragma once

#include <QRect>

#include "ui/fileview.h"

class QGroupBox;
class QLabel;
class QListWidget;
class QPushButton;
class QSpinBox;
class PaletteGrid;

class ArtView : public FileView
{
	Q_OBJECT

public:
	explicit ArtView(QWidget *parent = nullptr);
	QStringList paths() const override;
	int count() const;
	bool select(const QString &path, int record);
	// Where the window of the picture chosen shows things; empty when it has no such place.
	QRect area() const;
	void setArea(const QRect &r);

signals:
	void editAsked(const QString &path, int record);

protected:
	void fill() override;

private:
	void choose();
	void showPicture();
	QString path() const;
	int record() const;

	QListWidget *list_;
	QLabel *picture_, *about_;
	QPushButton *edit_;
	QGroupBox *areaBox_;
	QSpinBox *edge_[4];
	bool filling_ = false;
};

class ColoursView : public FileView
{
	Q_OBJECT

public:
	explicit ColoursView(QWidget *parent = nullptr);
	QStringList paths() const override { return {QStringLiteral("STATIC/U8PAL.PAL"), QStringLiteral("STATIC/XFORMPAL.DAT")}; }
	// The files with a change; empty when it cannot be.
	QByteArray withColour(int index, const QColor &c) const;
	// The colour laid over what is under it, this strongly, 0 to 1.
	QByteArray withMix(int index, const QColor &c, double strength) const;
	QByteArray fromImage(const QImage &image, QString *error) const;	// 256 pixels, or an image with 256 colours of its own

protected:
	void fill() override;

private:
	int mixOf(int index) const;	// where its table is in XFORMPAL.DAT's record, or -1
	QImage mixed(int index) const;

	PaletteGrid *grid_ = nullptr;
	QWidget *holder_;
	QListWidget *through_;
	QLabel *about_;
	QPushButton *change_, *save_, *replace_, *mix_;
	int current_ = 0;
};
