#include "ui/spriteeditor.h"

#include <QCollator>

#include <QButtonGroup>
#include <QCheckBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSettings>
#include <QSpinBox>
#include <QTextStream>
#include <QToolButton>
#include <QVBoxLayout>

#include <functional>

#include "data/sprites.h"
#include "data/world.h"
#include "ui/edits.h"

// ---- The canvas.

SpriteCanvas::SpriteCanvas(const Palette &palette, QWidget *parent) : QWidget(parent), palette_(palette)
{
	setMouseTracking(true);
	setFocusPolicy(Qt::StrongFocus);
}

void SpriteCanvas::setFrame(Frame *frame, const TypeInfo &type)
{
	frame_ = frame;
	type_ = type;
	updateGeometry();
	update();
}

void SpriteCanvas::setZoom(int zoom)
{
	zoom_ = std::clamp(zoom, 1, 24);
	updateGeometry();
	update();
}

// Room for the frame and the box around the hot spot.
QSize SpriteCanvas::sizeHint() const
{
	if (!frame_)
		return QSize(200, 200);
	const int xd = type_.xSize * 8, yd = type_.ySize * 8, zd = type_.zSize * 8;
	const QRect box(-xd, -xd / 2 - yd / 2 - zd, xd + yd + 1, xd / 2 + yd / 2 + zd + 1);
	const QRect all = box.united(QRect(-frame_->xoff, -frame_->yoff, frame_->width, frame_->height)).adjusted(-4, -4, 4, 4);
	return all.size() * zoom_;
}

// Where the hot spot is drawn.
QPointF SpriteCanvas::origin() const
{
	if (!frame_)
		return QPointF();
	const int xd = type_.xSize * 8, yd = type_.ySize * 8, zd = type_.zSize * 8;
	const QRect box(-xd, -xd / 2 - yd / 2 - zd, xd + yd + 1, xd / 2 + yd / 2 + zd + 1);
	const QRect all = box.united(QRect(-frame_->xoff, -frame_->yoff, frame_->width, frame_->height)).adjusted(-4, -4, 4, 4);
	const QPointF centre = QPointF(width(), height()) / 2 - QPointF(all.center()) * zoom_;
	return QPointF(std::floor(centre.x()), std::floor(centre.y()));
}

QPoint SpriteCanvas::pixelAt(QPointF w) const
{
	const QPointF p = (w - origin()) / zoom_;
	return QPoint(int(std::floor(p.x())) + frame_->xoff, int(std::floor(p.y())) + frame_->yoff);
}

void SpriteCanvas::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.fillRect(rect(), QColor(16, 16, 20));
	if (!frame_)
		return;
	const QPointF o = origin();
	const QRectF picture(o + QPointF(-frame_->xoff, -frame_->yoff) * zoom_, QSizeF(frame_->width, frame_->height) * zoom_);
	// A checkerboard shows what is transparent.
	for (int y = 0; y < frame_->height; y++)
		for (int x = 0; x < frame_->width; x++)
			if (((x / 4) + (y / 4)) & 1)
				p.fillRect(QRectF(picture.topLeft() + QPointF(x, y) * zoom_, QSizeF(zoom_, zoom_)), QColor(34, 34, 40));
	p.drawImage(picture, frame_->image);
	if (zoom_ >= 6)
	{
		p.setPen(QColor(255, 255, 255, 25));
		for (int x = 0; x <= frame_->width; x++)
			p.drawLine(picture.topLeft() + QPointF(x * zoom_, 0), picture.topLeft() + QPointF(x * zoom_, picture.height()));
		for (int y = 0; y <= frame_->height; y++)
			p.drawLine(picture.topLeft() + QPointF(0, y * zoom_), picture.topLeft() + QPointF(picture.width(), y * zoom_));
	}
	p.setPen(QPen(QColor(255, 255, 255, 80), 1, Qt::DashLine));
	p.setBrush(Qt::NoBrush);
	p.drawRect(picture.adjusted(-0.5, -0.5, 0.5, 0.5));
	p.setRenderHint(QPainter::Antialiasing, true);
	const QPointF hot = o + QPointF(0.5, 0.5) * zoom_;
	if (showBox_)
	{
		const qreal xd = type_.xSize * 8, yd = type_.ySize * 8, zd = type_.zSize * 8;
		auto at = [&](qreal dx, qreal dy, qreal dz) { return hot + QPointF(dx, dy - dz) * zoom_; };
		p.setPen(QPen(type_.solid ? QColor(255, 160, 60, 200) : QColor(120, 190, 255, 200), 1.5));
		p.drawPolygon(QPolygonF() << at(0, 0, zd) << at(-xd, -xd / 2, zd) << at(-xd + yd, -xd / 2 - yd / 2, zd) << at(yd, -yd / 2, zd));
		p.drawLine(at(0, 0, 0), at(-xd, -xd / 2, 0));
		p.drawLine(at(0, 0, 0), at(yd, -yd / 2, 0));
		p.drawLine(at(0, 0, 0), at(0, 0, zd));
		p.drawLine(at(-xd, -xd / 2, 0), at(-xd, -xd / 2, zd));
		p.drawLine(at(yd, -yd / 2, 0), at(yd, -yd / 2, zd));
	}
	p.setPen(QPen(Qt::white, 1.5));
	p.drawLine(hot - QPointF(6, 0), hot + QPointF(6, 0));
	p.drawLine(hot - QPointF(0, 6), hot + QPointF(0, 6));
}

void SpriteCanvas::apply(QPoint px, bool first)
{
	if (!frame_)
		return;
	if (tool_ == HotSpot)
	{
		frame_->xoff = px.x();
		frame_->yoff = px.y();
		emit changed();
		update();
		return;
	}
	if (px.x() < 0 || px.y() < 0 || px.x() >= frame_->width || px.y() >= frame_->height)
		return;
	const size_t at = size_t(px.y()) * frame_->width + px.x();
	if (tool_ == Picker)
	{
		if (first && frame_->opaque[at])
		{
			color_ = frame_->pixels[at];
			emit colorPicked(color_);
		}
		return;
	}
	if (tool_ == Fill)
	{
		if (!first)
			return;
		const bool wasOpaque = frame_->opaque[at];
		const uint8_t was = frame_->pixels[at];
		if (wasOpaque && was == color_)
			return;
		QVector<QPoint> todo{px};
		while (!todo.isEmpty())
		{
			const QPoint q = todo.takeLast();
			if (q.x() < 0 || q.y() < 0 || q.x() >= frame_->width || q.y() >= frame_->height)
				continue;
			const size_t i = size_t(q.y()) * frame_->width + q.x();
			if (bool(frame_->opaque[i]) != wasOpaque || (wasOpaque && frame_->pixels[i] != was))
				continue;
			frame_->opaque[i] = 1;
			frame_->pixels[i] = uint8_t(color_);
			todo << q + QPoint(1, 0) << q - QPoint(1, 0) << q + QPoint(0, 1) << q - QPoint(0, 1);
		}
	}
	else
	{
		frame_->opaque[at] = tool_ == Pencil;
		frame_->pixels[at] = tool_ == Pencil ? uint8_t(color_) : 0;
	}
	Sprites::makeImages(*frame_, palette_);
	emit changed();
	update();
}

void SpriteCanvas::mousePressEvent(QMouseEvent *e)
{
	if (!frame_ || e->button() != Qt::LeftButton)
		return;
	painting_ = true;
	apply(pixelAt(e->position()), true);
}

void SpriteCanvas::mouseMoveEvent(QMouseEvent *e)
{
	if (!frame_)
		return;
	const QPoint px = pixelAt(e->position());
	setToolTip(tr("Pixel %1, %2").arg(px.x()).arg(px.y()));
	if (painting_ && (tool_ == Pencil || tool_ == Eraser))
		apply(px, false);
}

void SpriteCanvas::mouseReleaseEvent(QMouseEvent *)
{
	painting_ = false;
}

void SpriteCanvas::wheelEvent(QWheelEvent *e)
{
	setZoom(zoom_ + (e->angleDelta().y() > 0 ? 1 : -1));
}

// ---- The palette.

PaletteGrid::PaletteGrid(const Palette &palette, QWidget *parent) : QWidget(parent), palette_(palette)
{
	setToolTip(tr("The game's palette (U8PAL.PAL): click a colour to paint with it"));
	setMinimumSize(16 * 9, 16 * 9);
}

void PaletteGrid::setCurrent(int index)
{
	current_ = index & 0xff;
	update();
}

void PaletteGrid::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	const qreal cell = std::min(width(), height()) / 16.0;
	for (int i = 0; i < 256; i++)
		p.fillRect(QRectF((i % 16) * cell, (i / 16) * cell, cell, cell), QColor(palette_.color(i)));
	p.setPen(QPen(Qt::white, 2));
	p.setBrush(Qt::NoBrush);
	p.drawRect(QRectF((current_ % 16) * cell + 1, (current_ / 16) * cell + 1, cell - 2, cell - 2));
}

void PaletteGrid::mousePressEvent(QMouseEvent *e)
{
	const qreal cell = std::min(width(), height()) / 16.0;
	const int x = int(e->position().x() / cell), y = int(e->position().y() / cell);
	if (x < 0 || x >= 16 || y < 0 || y >= 16)
		return;
	setCurrent(y * 16 + x);
	emit chosen(current_);
}

// ---- The dialog.

QString SpriteEditor::name() const
{
	return file_.isEmpty() ? tr("Shape %1 Sprite").arg(shape_) : file_.endsWith(QLatin1String("U8MOUSE.SHP")) ? tr("Mouse Pointer")
		: file_.endsWith(QLatin1String("U8FONTS.FLX")) ? tr("Font %1").arg(shape_) : tr("Interface Picture %1").arg(shape_);
}

// The box is a shape's.
TypeInfo SpriteEditor::typeShown() const { return file_.isEmpty() ? world_.shapes().type(target_->value()) : TypeInfo(); }

QByteArray SpriteEditor::recordIn(const QByteArray &file) const
{
	Flex f;
	return !file_.endsWith(QLatin1String(".FLX")) ? file : f.setData(file, file_, nullptr) ? f.record(shape_) : QByteArray();
}

QByteArray SpriteEditor::encoded(QString *error) const
{
	// Its letters are drawn by code that knows no packed ones: each stays as it was, and a new one is as the first.
	QVector<Frame> frames = frames_;
	for (int i = 0; i < frames.size(); i++)
		frames[i].packed = first_.isEmpty() || first_[i < first_.size() ? i : 0].packed;
	if (frames.size() < first_.size())
	{
		*error = tr("There were %1 pictures, and the game asks for each by its number: none can go.").arg(first_.size());
		return QByteArray();
	}
	return Sprites::encodeRecord(frames, error);
}

SpriteEditor::SpriteEditor(const World &world, Editor *editor, const QString &file, int shape, int frame, QWidget *parent)
	: QDialog(parent), world_(world), editor_(editor), file_(file), shape_(shape)
{
	setWindowTitle(name());
	setModal(false);
	frames_ = file_.isEmpty() ? world.shapes().frames(shape) : Sprites::framesOf(recordIn(world.media(file_)), world.shapes().palette());
	if (!file_.isEmpty())
		first_ = frames_;
	for (Frame &f : frames_)
		if (f.width <= 0 || f.height <= 0)
			f = Sprites::blank(1, 1, world.shapes().palette());
	if (frames_.isEmpty())
		frames_ << Sprites::blank(32, 32, world.shapes().palette());
	current_ = std::clamp(frame, 0, int(frames_.size()) - 1);

	canvas_ = new SpriteCanvas(world.shapes().palette());
	auto *scroll = new QScrollArea;
	scroll->setWidget(canvas_);
	scroll->setWidgetResizable(true);
	scroll->setMinimumSize(420, 360);
	palette_ = new PaletteGrid(world.shapes().palette());
	colorLabel_ = new QLabel;
	connect(palette_, &PaletteGrid::chosen, this, [this](int i) {
		canvas_->setColor(i);
		colorLabel_->setText(tr("Colour %1").arg(i));
	});
	connect(canvas_, &SpriteCanvas::colorPicked, this, [this](int i) {
		palette_->setCurrent(i);
		colorLabel_->setText(tr("Colour %1").arg(i));
	});
	connect(canvas_, &SpriteCanvas::changed, this, &SpriteEditor::frameEdited);
	canvas_->setColor(15);
	palette_->setCurrent(15);
	colorLabel_->setText(tr("Colour 15"));

	// Tools.
	auto *tools = new QHBoxLayout;
	auto *group = new QButtonGroup(this);
	const struct { SpriteCanvas::Tool tool; const char *name, *tip; } toolRows[] = {
		{SpriteCanvas::Pencil, QT_TR_NOOP("Pencil"), QT_TR_NOOP("Paint pixels with the chosen colour")},
		{SpriteCanvas::Eraser, QT_TR_NOOP("Eraser"), QT_TR_NOOP("Make pixels transparent")},
		{SpriteCanvas::Fill, QT_TR_NOOP("Fill"), QT_TR_NOOP("Fill the pixels of one colour (or the transparent ones) "
			"joined to the one clicked")},
		{SpriteCanvas::Picker, QT_TR_NOOP("Pick"), QT_TR_NOOP("Take the colour of the pixel clicked")},
		{SpriteCanvas::HotSpot, QT_TR_NOOP("Hot spot"), QT_TR_NOOP("Click where the item's position is: the corner of "
			"its box nearest the viewer, at the bottom")},
	};
	for (const auto &t : toolRows)
	{
		auto *b = new QToolButton;
		b->setText(tr(t.name));
		b->setToolTip(tr(t.tip));
		b->setCheckable(true);
		b->setChecked(t.tool == SpriteCanvas::Pencil);
		group->addButton(b);
		const SpriteCanvas::Tool tool = t.tool;
		connect(b, &QToolButton::clicked, this, [this, tool] { canvas_->setTool(tool); });
		tools->addWidget(b);
	}
	zoom_ = new QSpinBox;
	zoom_->setRange(1, 24);
	zoom_->setValue(6);
	zoom_->setPrefix(tr("Zoom "));
	zoom_->setSuffix(QStringLiteral("x"));
	connect(zoom_, &QSpinBox::valueChanged, canvas_, &SpriteCanvas::setZoom);
	auto *box = new QCheckBox(tr("Box"));
	box->setChecked(true);
	box->setToolTip(tr("The shape's box (Shape Properties), drawn from the hot spot"));
	connect(box, &QCheckBox::toggled, canvas_, &SpriteCanvas::setShowBox);
	tools->addStretch();
	tools->addWidget(box);
	tools->addWidget(zoom_);

	// Frames.
	frameList_ = new QListWidget;
	frameList_->setIconSize(QSize(48, 48));
	frameList_->setMaximumWidth(150);
	connect(frameList_, &QListWidget::currentRowChanged, this, [this](int row) {
		if (!filling_ && row >= 0)
			showFrame(row);
	});
	auto button = [&](const QString &text, const QString &tip, std::function<void()> fn) {
		auto *b = new QPushButton(text);
		b->setToolTip(tip);
		connect(b, &QPushButton::clicked, this, [fn] { fn(); });
		return b;
	};
	auto *frameButtons = new QGridLayout;
	frameButtons->addWidget(button(tr("New"), tr("A new frame, transparent, the size of this one"), [this] {
		const Frame &f = frames_[current_];
		frames_.insert(current_ + 1, Sprites::blank(f.width, f.height, world_.shapes().palette()));
		frames_[current_ + 1].xoff = f.xoff;
		frames_[current_ + 1].yoff = f.yoff;
		dirty_ = true;
		fillFrameList();
		showFrame(current_ + 1);
	}), 0, 0);
	frameButtons->addWidget(button(tr("Copy"), tr("A copy of this frame after it"), [this] {
		frames_.insert(current_ + 1, frames_[current_]);
		dirty_ = true;
		fillFrameList();
		showFrame(current_ + 1);
	}), 0, 1);
	frameButtons->addWidget(button(tr("Delete"), tr("Take this frame away (items showing a later frame then show the "
		"next one)"), [this] {
		if (frames_.size() <= 1)
			return;
		frames_.removeAt(current_);
		dirty_ = true;
		fillFrameList();
		showFrame(std::min(current_, int(frames_.size()) - 1));
	}), 1, 0);
	frameButtons->addWidget(button(tr("Up"), tr("Move this frame before the one above"), [this] {
		if (current_ <= 0)
			return;
		frames_.swapItemsAt(current_, current_ - 1);
		dirty_ = true;
		fillFrameList();
		showFrame(current_ - 1);
	}), 1, 1);

	// The frame's size and hot spot.
	auto spin = [&](int min, int max, const QString &tip) {
		auto *s = new QSpinBox;
		s->setRange(min, max);
		s->setToolTip(tip);
		return s;
	};
	width_ = spin(1, file_.isEmpty() ? int(Sprites::MaxWidth) : int(Sprites::ScreenWidth), tr("Width in pixels; growing or shrinking keeps the top left"));
	height_ = spin(1, Sprites::MaxHeight, tr("Height in pixels; growing or shrinking keeps the top left"));
	xoff_ = spin(-512, 512, tr("The hot spot, from the left: where the item's position is drawn"));
	yoff_ = spin(-512, 512, tr("The hot spot, from the top"));
	for (QSpinBox *s : {width_, height_})
		connect(s, &QSpinBox::editingFinished, this, [this] {
			if (width_->value() != frames_[current_].width || height_->value() != frames_[current_].height)
				resizeFrame(width_->value(), height_->value());
		});
	for (QSpinBox *s : {xoff_, yoff_})
		connect(s, &QSpinBox::valueChanged, this, [this] {
			if (filling_)
				return;
			frames_[current_].xoff = xoff_->value();
			frames_[current_].yoff = yoff_->value();
			frameEdited();
			canvas_->update();
		});
	auto *sizeBox = new QGroupBox(tr("Frame"));
	auto *sizeForm = new QFormLayout(sizeBox);
	auto *wh = new QHBoxLayout;
	wh->addWidget(width_);
	wh->addWidget(new QLabel(QStringLiteral("×")));
	wh->addWidget(height_);
	sizeForm->addRow(tr("Size"), wh);
	auto *hs = new QHBoxLayout;
	hs->addWidget(xoff_);
	hs->addWidget(yoff_);
	sizeForm->addRow(tr("Hot spot"), hs);

	target_ = spin(1, 2047, tr("The shape the frames are written to. Shapes %1 to %2 are unused, for new ones.")
		.arg(int(Sprites::FirstFree)).arg(int(Sprites::LastSafe)));
	target_->setValue(shape);
	connect(target_, &QSpinBox::valueChanged, this, &SpriteEditor::updateChecks);

	checks_ = new QLabel;
	checks_->setWordWrap(true);
	checks_->setTextFormat(Qt::RichText);
	checks_->setMinimumWidth(240);

	auto *importButton = button(tr("Import PNG..."), tr("Images in place of this frame (several: from this frame on, adding "
		"frames as needed). Colours become the nearest of the game's palette; pixels less than half opaque are transparent."),
		[this] {
		const QStringList paths = QFileDialog::getOpenFileNames(this, tr("Import images"),
			QSettings().value("sprites/folder").toString(), tr("Images (*.png *.bmp *.gif)"));
		if (paths.isEmpty())
			return;
		QSettings().setValue("sprites/folder", QFileInfo(paths.first()).absolutePath());
		QString error;
		if (!importImages(paths, &error))
			QMessageBox::warning(this, windowTitle(), error);
	});
	auto *exportButton = button(tr("Export PNG..."), tr("Every frame as a PNG image (shape_N_fM.png), with the hot spots "
		"in the images and in shape_N.txt beside them"), [this] {
		const QString dir = QFileDialog::getExistingDirectory(this, tr("Export to"), QSettings().value("sprites/folder").toString());
		if (dir.isEmpty())
			return;
		QSettings().setValue("sprites/folder", dir);
		QString error;
		if (!exportImages(QDir(dir).filePath(file_.isEmpty() ? QStringLiteral("shape_%1").arg(shape_) : name().toLower().replace(QLatin1Char(' '), QLatin1Char('_'))), &error))
			QMessageBox::warning(this, windowTitle(), error);
	});
	apply_ = button(tr("Apply"), tr("Write the frames to the shape (saved to STATIC/U8SHAPES.FLX with File > Save)"), [this] {
		apply();
	});
	auto *close = button(tr("Close"), QString(), [this] { reject(); });

	auto *left = new QVBoxLayout;
	left->addWidget(new QLabel(tr("Frames")));
	left->addWidget(frameList_, 1);
	left->addLayout(frameButtons);
	auto *middle = new QVBoxLayout;
	middle->addLayout(tools);
	middle->addWidget(scroll, 1);
	auto *right = new QVBoxLayout;
	right->addWidget(palette_);
	right->addWidget(colorLabel_);
	right->addWidget(sizeBox);
	if (file_.isEmpty())
	{
		auto *targetRow = new QFormLayout;
		targetRow->addRow(tr("Write to shape"), target_);
		right->addLayout(targetRow);
	}
	else
	{
		target_->setParent(this);
		target_->hide();
		box->hide();
	}
	right->addWidget(checks_, 1);
	auto *top = new QHBoxLayout;
	top->addLayout(left);
	top->addLayout(middle, 1);
	top->addLayout(right);
	auto *bottom = new QHBoxLayout;
	bottom->addWidget(importButton);
	bottom->addWidget(exportButton);
	bottom->addStretch();
	bottom->addWidget(apply_);
	bottom->addWidget(close);
	auto *v = new QVBoxLayout(this);
	v->addLayout(top, 1);
	v->addLayout(bottom);
	resize(1000, 640);

	fillFrameList();
	showFrame(current_);
}

void SpriteEditor::setTarget(int shape)
{
	target_->setValue(shape);
}

void SpriteEditor::fillFrameList()
{
	filling_ = true;
	frameList_->clear();
	for (int i = 0; i < frames_.size(); i++)
	{
		const Frame &f = frames_[i];
		QPixmap icon(48, 48);
		icon.fill(QColor(16, 16, 20));
		QPainter p(&icon);
		const qreal s = std::min(1.0, std::min(48.0 / std::max(1, f.width), 48.0 / std::max(1, f.height)));
		const QSizeF size = QSizeF(f.width, f.height) * s;
		p.drawImage(QRectF(QPointF((48 - size.width()) / 2, (48 - size.height()) / 2), size), f.image);
		p.end();
		frameList_->addItem(new QListWidgetItem(QIcon(icon), QString::number(i)));
	}
	frameList_->setCurrentRow(current_);
	filling_ = false;
}

void SpriteEditor::showFrame(int index)
{
	current_ = std::clamp(index, 0, int(frames_.size()) - 1);
	Frame &f = frames_[current_];
	filling_ = true;
	frameList_->setCurrentRow(current_);
	width_->setValue(f.width);
	height_->setValue(f.height);
	xoff_->setValue(f.xoff);
	yoff_->setValue(f.yoff);
	filling_ = false;
	canvas_->setFrame(&f, typeShown());
	updateChecks();
}

void SpriteEditor::frameEdited()
{
	dirty_ = true;
	const Frame &f = frames_[current_];
	filling_ = true;
	xoff_->setValue(f.xoff);
	yoff_->setValue(f.yoff);
	filling_ = false;
	if (QListWidgetItem *it = frameList_->item(current_))
	{
		QPixmap icon(48, 48);
		icon.fill(QColor(16, 16, 20));
		QPainter p(&icon);
		const qreal s = std::min(1.0, std::min(48.0 / std::max(1, f.width), 48.0 / std::max(1, f.height)));
		const QSizeF size = QSizeF(f.width, f.height) * s;
		p.drawImage(QRectF(QPointF((48 - size.width()) / 2, (48 - size.height()) / 2), size), f.image);
		p.end();
		it->setIcon(QIcon(icon));
	}
	updateChecks();
}

void SpriteEditor::resizeFrame(int width, int height)
{
	Frame &f = frames_[current_];
	Frame n = Sprites::blank(width, height, world_.shapes().palette());
	n.xoff = f.xoff;
	n.yoff = f.yoff;
	for (int y = 0; y < std::min(height, f.height); y++)
		for (int x = 0; x < std::min(width, f.width); x++)
		{
			n.pixels[size_t(y) * width + x] = f.pixels[size_t(y) * f.width + x];
			n.opaque[size_t(y) * width + x] = f.opaque[size_t(y) * f.width + x];
		}
	Sprites::makeImages(n, world_.shapes().palette());
	f = n;
	canvas_->setFrame(&f, typeShown());
	frameEdited();
}

void SpriteEditor::updateChecks()
{
	const int target = target_->value();
	Sprites::Check c;
	if (!file_.isEmpty())
	{
		QString why;
		if (encoded(&why).isEmpty())
			c.errors << why;
	}
	else
		c = Sprites::checkShape(target, frames_, world_.shapes().type(target));
	QString html;
	for (const QString &e : c.errors)
		html += QStringLiteral("<p style='color:#ff7070'>%1</p>").arg(e.toHtmlEscaped());
	for (const QString &w : c.warnings)
		html += QStringLiteral("<p style='color:#e0c060'>%1</p>").arg(w.toHtmlEscaped());
	if (html.isEmpty())
		html = tr("<p style='color:#80d080'>The game can draw these frames.</p>");
	html += tr("<p style='color:#9aa4b0'>%n frame(s).</p>", nullptr, int(frames_.size()));
	if (file_.isEmpty() && target != shape_ && world_.shapes().frameCount(target) > 0)
		html += tr("<p style='color:#e0c060'>Shape %1 has frames of its own, which these replace.</p>").arg(target);
	checks_->setText(html);
	apply_->setEnabled(c.errors.isEmpty());
}

bool SpriteEditor::importImages(const QStringList &paths, QString *error)
{
	QStringList sorted = paths;
	// f101 comes before f1000.
	QCollator order;
	order.setNumericMode(true);
	order.setCaseSensitivity(Qt::CaseInsensitive);
	std::sort(sorted.begin(), sorted.end(), order);
	// Hot spots from the text file export writes, when the images came from there.
	QHash<QString, QPoint> spots;
	for (const QString &path : sorted)
	{
		const QFileInfo info(path);
		const QString base = info.completeBaseName().section(QStringLiteral("_f"), 0, 0);
		QFile list(info.dir().filePath(base + QStringLiteral(".txt")));
		if (!list.open(QIODevice::ReadOnly | QIODevice::Text))
			continue;
		static const QRegularExpression line(QStringLiteral("^frame\\s+(\\d+)\\s+(-?\\d+)\\s+(-?\\d+)"));
		for (const QString &l : QString::fromUtf8(list.readAll()).split(QLatin1Char('\n')))
		{
			const auto m = line.match(l.trimmed());
			if (m.hasMatch())
				spots.insert(info.dir().filePath(QStringLiteral("%1_f%2.png").arg(base).arg(m.captured(1).toInt(), 3, 10, QLatin1Char('0'))),
					QPoint(m.captured(2).toInt(), m.captured(3).toInt()));
		}
	}
	QStringList notes;
	int at = current_;
	QVector<Frame> frames = frames_;	// all the images or none
	for (const QString &path : sorted)
	{
		QImageReader reader(path);
		const QImage image = reader.read();
		if (image.isNull())
		{
			if (error)
				*error = tr("%1: %2").arg(QFileInfo(path).fileName(), reader.errorString());
			return false;
		}
		const int widest = file_.isEmpty() ? int(Sprites::MaxWidth) : int(Sprites::ScreenWidth), tallest = file_.isEmpty() ? int(Sprites::MaxHeight) : int(Sprites::ScreenHeight);
		if (image.width() > widest || image.height() > tallest)
		{
			if (error)
				*error = tr("%1 is %2 x %3 pixels; a frame can be at most %4 x %5.").arg(QFileInfo(path).fileName())
					.arg(image.width()).arg(image.height()).arg(widest).arg(tallest);
			return false;
		}
		// The hot spot: from the image, from export's list, from the frame replaced when it is the
		// same size, or the bottom middle.
		QPoint spot(image.width() / 2, image.height() - 1);
		const QString text = image.text(QStringLiteral("u8.hotspot"));
		if (!text.isEmpty() && text.contains(QLatin1Char(',')))
			spot = QPoint(text.section(QLatin1Char(','), 0, 0).toInt(), text.section(QLatin1Char(','), 1, 1).toInt());
		else if (spots.contains(QDir::cleanPath(path)) || spots.contains(path))
			spot = spots.value(spots.contains(path) ? path : QDir::cleanPath(path));
		else if (at < frames.size() && frames[at].width == image.width() && frames[at].height == image.height())
			spot = QPoint(frames[at].xoff, frames[at].yoff);
		int far = 0;
		Frame f = Sprites::fromImage(image, spot.x(), spot.y(), world_.shapes().palette(), &far);
		if (far > 0)
			notes << tr("%1: %n pixel(s) had colours far from the game's palette.", nullptr, far).arg(QFileInfo(path).fileName());
		if (at < frames.size())
			frames[at] = f;
		else
			frames << f;
		at++;
	}
	if (frames.size() > Sprites::MaxFrames)
	{
		if (error)
			*error = tr("That makes %1 frames; a shape can have at most %2.").arg(frames.size()).arg(int(Sprites::MaxFrames));
		return false;
	}
	frames_ = frames;
	dirty_ = true;
	fillFrameList();
	showFrame(current_);
	if (!notes.isEmpty())
		QMessageBox::information(this, windowTitle(), notes.join(QLatin1Char('\n')));
	return true;
}

bool SpriteEditor::exportImages(const QString &basePath, QString *error) const
{
	QFile list(basePath + QStringLiteral(".txt"));
	if (!list.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate))
	{
		if (error)
			*error = list.errorString();
		return false;
	}
	QTextStream out(&list);
	out << "# u8edit sprite: frame N hot-spot-x hot-spot-y (the item's position, from the image's top left)\n";
	out << "shape " << shape_ << "\n";
	for (int i = 0; i < frames_.size(); i++)
	{
		const Frame &f = frames_[i];
		QImage image = Sprites::toImage(f, world_.shapes().palette());
		image.setText(QStringLiteral("u8.hotspot"), QStringLiteral("%1,%2").arg(f.xoff).arg(f.yoff));
		const QString path = QStringLiteral("%1_f%2.png").arg(basePath).arg(i, 3, 10, QLatin1Char('0'));
		if (!image.save(path, "PNG"))
		{
			if (error)
				*error = tr("Cannot write %1").arg(path);
			return false;
		}
		out << "frame " << i << " " << f.xoff << " " << f.yoff << "\n";
	}
	return true;
}

bool SpriteEditor::apply()
{
	if (!file_.isEmpty())
	{
		QString why;
		QByteArray made = encoded(&why);
		if (made.isEmpty())
			return false;
		if (file_.endsWith(QLatin1String(".FLX")))
		{
			Flex f;
			if (!f.setData(world_.media(file_), file_, &why))
				return false;
			QVector<QByteArray> records;
			for (int i = 0; i < f.count(); i++)
				records << (i == shape_ ? made : f.record(i));
			made = buildFlex(f.bytes(), records, f.bytes().size() >= 0x60 && read32(f.bytes().constData() + 0x5c) == uint32_t(f.bytes().size()));
		}
		editor_->editMedia(file_, made, tr("Change %1").arg(name()));
		dirty_ = false;
		showFrame(current_);
		return true;
	}
	const int target = target_->value();
	const Sprites::Check c = Sprites::checkShape(target, frames_, world_.shapes().type(target));
	if (!c.errors.isEmpty())
		return false;
	if (!editor_->editShapeFrames(target, frames_, tr("Change shape %1's frames").arg(target)))
		return false;
	shape_ = target;
	setWindowTitle(tr("Shape %1 Sprite").arg(shape_));
	dirty_ = false;
	// The step to undo has the frames now, and these are a copy: the canvas must paint on this one.
	showFrame(current_);
	return true;
}

void SpriteEditor::reject()
{
	if (dirty_)
	{
		const auto answer = QMessageBox::question(this, windowTitle(), tr("Apply the changes to the frames first?"),
			QMessageBox::Apply | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Apply);
		if (answer == QMessageBox::Cancel)
			return;
		if (answer == QMessageBox::Apply && !apply())
			return;
	}
	QDialog::reject();
}
