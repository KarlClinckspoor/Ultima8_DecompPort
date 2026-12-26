#include "ui/artview.h"

#include <QColorDialog>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPushButton>
#include <QSpinBox>
#include <QSplitter>
#include <QVBoxLayout>

#include "data/sprites.h"
#include "data/world.h"
#include "ui/flowlayout.h"
#include "ui/spriteeditor.h"

static const char Gumps[] = "STATIC/U8GUMPS.FLX", Areas[] = "STATIC/GUMPAGE.DAT", Mouse[] = "STATIC/U8MOUSE.SHP", Fonts[] = "STATIC/U8FONTS.FLX";
static const char Colours[] = "STATIC/U8PAL.PAL", Mixes[] = "STATIC/XFORMPAL.DAT";
enum { AreaBytes = 8 };

ArtView::ArtView(QWidget *parent) : FileView(parent)
{
	list_ = new QListWidget;
	list_->setViewMode(QListView::IconMode);
	list_->setResizeMode(QListView::Adjust);
	list_->setMovement(QListView::Static);
	list_->setIconSize(QSize(96, 72));
	list_->setGridSize(QSize(116, 100));
	list_->setUniformItemSizes(true);
	picture_ = new QLabel;
	picture_->setAlignment(Qt::AlignCenter);
	picture_->setMinimumSize(160, 160);
	picture_->setStyleSheet("background: #303038; border: 1px solid #444;");
	edit_ = new QPushButton(tr("&Edit..."));
	edit_->setToolTip(tr("Paint it, or take it from and save it as images"));
	about_ = new QLabel;
	about_->setWordWrap(true);
	areaBox_ = new QGroupBox(tr("Where the window shows what is in it"));
	auto *form = new FlowLayout(areaBox_);
	const char *names[] = {QT_TR_NOOP("Left "), QT_TR_NOOP("Top "), QT_TR_NOOP("Right "), QT_TR_NOOP("Bottom ")};
	for (int i = 0; i < 4; i++)
	{
		edge_[i] = new QSpinBox;
		edge_[i]->setRange(0, i % 2 ? 199 : 319);
		edge_[i]->setPrefix(tr(names[i]));
		edge_[i]->setKeyboardTracking(false);
		form->addWidget(edge_[i]);
		connect(edge_[i], &QSpinBox::valueChanged, this, [this] {
			if (!filling_)
				setArea(QRect(QPoint(edge_[0]->value(), edge_[1]->value()), QPoint(edge_[2]->value(), edge_[3]->value())));
		});
	}
	auto *right = new QWidget;
	auto *v = new QVBoxLayout(right);
	v->setContentsMargins(0, 0, 0, 0);
	v->addWidget(picture_, 1);
	v->addWidget(about_);
	v->addWidget(areaBox_);
	auto *bar = new QHBoxLayout;
	bar->addWidget(edit_);
	bar->addStretch();
	v->addLayout(bar);
	auto *split = new QSplitter;
	split->addWidget(list_);
	split->addWidget(right);
	split->setSizes({500, 500});
	auto *h = new QVBoxLayout(this);
	h->setContentsMargins(4, 4, 4, 4);
	h->addWidget(split);
	connect(list_, &QListWidget::currentRowChanged, this, [this] { if (!filling_) choose(); });
	connect(list_, &QListWidget::itemDoubleClicked, edit_, &QPushButton::click);
	connect(edit_, &QPushButton::clicked, this, [this] {
		if (record() >= 0)
			emit editAsked(path(), record());
	});
	fill();
}

QStringList ArtView::paths() const { return {Gumps, Areas, Mouse, Fonts, Colours}; }
int ArtView::count() const { return list_->count(); }
QString ArtView::path() const { return list_->currentItem() ? list_->currentItem()->data(Qt::UserRole).toString() : QString(); }
int ArtView::record() const { return list_->currentItem() ? list_->currentItem()->data(Qt::UserRole + 1).toInt() : -1; }

bool ArtView::select(const QString &path, int record)
{
	for (int i = 0; i < list_->count(); i++)
		if (list_->item(i)->data(Qt::UserRole).toString() == path && list_->item(i)->data(Qt::UserRole + 1).toInt() == record)
		{
			list_->setCurrentRow(i);
			return true;
		}
	return false;
}

static QImage sheet(const QVector<Frame> &frames, int most, int columns)
{
	int w = 1, h = 1;
	const int n = std::min(int(frames.size()), most);
	for (int i = 0; i < n; i++)
	{
		w = std::max(w, frames[i].width);
		h = std::max(h, frames[i].height);
	}
	columns = std::clamp(n, 1, std::max(1, columns / (w + 1)));
	QImage out(columns * (w + 1), std::max(1, (n + columns - 1) / columns) * (h + 1), QImage::Format_ARGB32_Premultiplied);
	out.fill(Qt::transparent);
	QPainter p(&out);
	for (int i = 0; i < n; i++)
		p.drawImage(i % columns * (w + 1), i / columns * (h + 1), frames[i].image);
	return out;
}

void ArtView::fill()
{
	const QString was = path();
	const int number = record();
	filling_ = true;
	list_->clear();
	if (world_)
	{
		const Palette &palette = world_->shapes().palette();
		auto add = [&](const QString &name, const QString &path, int record, const QByteArray &bytes, int from) {
			const QImage all = sheet(Sprites::framesOf(bytes, palette).mid(from), 24, 90);
			QPixmap icon(96, 72);
			icon.fill(QColor(48, 48, 56));
			QPainter p(&icon);
			const QImage small = all.width() > 96 || all.height() > 72 ? all.scaled(96, 72, Qt::KeepAspectRatio, Qt::SmoothTransformation) : all;
			p.drawImage((96 - small.width()) / 2, (72 - small.height()) / 2, small);
			p.end();
			auto *item = new QListWidgetItem(QIcon(icon), name, list_);
			item->setData(Qt::UserRole, path);
			item->setData(Qt::UserRole + 1, record);
		};
		if (const QByteArray mouse = world_->media(Mouse); !mouse.isEmpty())
			add(tr("Mouse pointer"), Mouse, 0, mouse, 0);
		Flex f;
		if (f.setData(world_->media(Gumps), Gumps, nullptr))
			for (int i = 0; i < f.count(); i++)
				if (f.size(i))
					add(tr("Picture %1").arg(i), Gumps, i, f.record(i), 0);
		if (f.setData(world_->media(Fonts), Fonts, nullptr))
			for (int i = 0; i < f.count(); i++)
				if (f.size(i))
					add(tr("Font %1").arg(i), Fonts, i, f.record(i), 'A');
	}
	filling_ = false;
	if (!select(was, number))
		list_->setCurrentRow(list_->count() ? 0 : -1);
	choose();
}

QRect ArtView::area() const
{
	const QByteArray all = world_ ? world_->media(Areas) : QByteArray();
	const int at = (record() - 1) * AreaBytes;	// from picture 1 on (ContainerGump)
	if (path() != QLatin1String(Gumps) || at < 0 || at + AreaBytes > all.size())
		return QRect();
	const char *p = all.constData() + at;
	return QRect(QPoint(int16_t(read16(p)), int16_t(read16(p + 2))), QPoint(int16_t(read16(p + 4)), int16_t(read16(p + 6))));
}

void ArtView::setArea(const QRect &r)
{
	if (area().isNull() || r == area())
		return;
	if (r.right() <= r.left() || r.bottom() <= r.top())
	{
		emit refused(tr("Right and bottom must be past left and top."));
		return choose();
	}
	QByteArray all = world_->media(Areas);
	const int v[] = {r.left(), r.top(), r.right(), r.bottom()};
	for (int i = 0; i < 4; i++)
	{
		all[(record() - 1) * AreaBytes + i * 2] = char(v[i] & 0xff);
		all[(record() - 1) * AreaBytes + i * 2 + 1] = char(v[i] >> 8 & 0xff);
	}
	emit changeAsked(Areas, all, tr("Change where picture %1 shows things").arg(record()));
}

void ArtView::choose()
{
	filling_ = true;
	const QRect a = area();
	// Those that show nothing have a place of 0 by 0.
	areaBox_->setVisible(a.width() > 1 && a.height() > 1);
	const int v[] = {a.left(), a.top(), a.right(), a.bottom()};
	for (int i = 0; i < 4; i++)
		edge_[i]->setValue(v[i]);
	edit_->setEnabled(record() >= 0);
	filling_ = false;
	showPicture();
}

void ArtView::showPicture()
{
	QVector<Frame> frames;
	if (world_ && record() >= 0)
	{
		QByteArray bytes = world_->media(path());
		Flex f;
		if (path() != QLatin1String(Mouse))
			bytes = f.setData(bytes, path(), nullptr) ? f.record(record()) : QByteArray();
		frames = Sprites::framesOf(bytes, world_->shapes().palette());
	}
	QImage all = sheet(frames, 256, 320);
	if (areaBox_->isVisibleTo(this))
	{
		QPainter p(&all);
		p.setPen(QColor(255, 220, 60));
		p.drawRect(area().adjusted(0, 0, -1, -1));
	}
	const int zoom = std::clamp(std::min(picture_->width() / std::max(1, all.width()), picture_->height() / std::max(1, all.height())), 1, 4);
	picture_->setPixmap(QPixmap::fromImage(all.scaled(all.size() * zoom)));
	about_->setText(frames.isEmpty() ? QString() : frames.size() == 1 ? tr("One picture, %1 x %2.").arg(frames[0].width).arg(frames[0].height)
		: tr("%1 pictures: %2").arg(frames.size()).arg(path() == QLatin1String(Fonts) ? tr("a letter's number is its byte in the texts.")
			: path() == QLatin1String(Mouse) ? tr("the pointer's directions and what it says can be done.") : tr("as it is, pressed or lit, and so on.")));
}

// ---- Colours ----

ColoursView::ColoursView(QWidget *parent) : FileView(parent)
{
	holder_ = new QWidget;
	(new QVBoxLayout(holder_))->setContentsMargins(0, 0, 0, 0);
	through_ = new QListWidget;
	through_->setMinimumWidth(120);
	through_->setIconSize(QSize(256, 24));
	change_ = new QPushButton(tr("&Change..."));
	save_ = new QPushButton(tr("Save as a PN&G..."));
	replace_ = new QPushButton(tr("&Replace..."));
	replace_->setToolTip(tr("With the colours of an image: 256 pixels, or an image that has 256 colours of its own"));
	mix_ = new QPushButton(tr("&Mix..."));
	mix_->setToolTip(tr("The colour laid over what is under it; its alpha is how strongly"));
	about_ = new QLabel;
	about_->setWordWrap(true);
	auto *bar = new FlowLayout;
	for (QWidget *w : {change_, save_, replace_})
		bar->addWidget(w);
	auto *left = new QVBoxLayout;
	auto *all = new QLabel(tr("The colours of everything the game draws"));
	all->setWordWrap(true);
	left->addWidget(all);
	left->addWidget(holder_);
	left->addLayout(bar);
	left->addWidget(about_);
	left->addStretch();
	auto *right = new QVBoxLayout;
	auto *over = new QLabel(tr("See-through colours, over each of the 256"));
	over->setWordWrap(true);
	right->addWidget(over);
	right->addWidget(through_, 1);
	right->addWidget(mix_, 0, Qt::AlignLeft);
	auto *h = new QHBoxLayout(this);
	h->addLayout(left, 1);
	h->addLayout(right, 1);
	connect(change_, &QPushButton::clicked, this, [this] {
		const QColor c = QColorDialog::getColor(QColor::fromRgb(world_->shapes().palette().color(current_)), this, tr("Colour %1").arg(current_));
		if (c.isValid())
			emit changeAsked(Colours, withColour(current_, c), tr("Change colour %1").arg(current_));
	});
	connect(mix_, &QPushButton::clicked, this, [this] {
		const int index = through_->currentItem() ? through_->currentItem()->data(Qt::UserRole).toInt() : -2;
		if (index == -2)
			return;
		QColor start = index < 0 ? QColor(60, 60, 60) : QColor::fromRgb(world_->shapes().palette().color(index));
		start.setAlphaF(0.4f);
		const QColor c = QColorDialog::getColor(start, this, tr("Mix"), QColorDialog::ShowAlphaChannel);
		if (c.isValid())
			emit changeAsked(Mixes, withMix(index, c, c.alphaF()), tr("Change how a see-through colour mixes"));
	});
	connect(save_, &QPushButton::clicked, this, [this] {
		const QString to = QFileDialog::getSaveFileName(this, tr("Save the Colours"), "u8pal.png", tr("Images (*.png)"));
		if (to.isEmpty())
			return;
		QImage out(16, 16, QImage::Format_RGB32);
		for (int i = 0; i < 256; i++)
			out.setPixel(i % 16, i / 16, world_->shapes().palette().color(i));
		if (!out.save(to))
			emit refused(tr("%1 could not be written.").arg(to));
	});
	connect(replace_, &QPushButton::clicked, this, [this] {
		const QString from = QFileDialog::getOpenFileName(this, tr("Other Colours"), QString(), tr("Images (*.png *.gif *.bmp)"));
		if (from.isEmpty())
			return;
		QString error;
		const QByteArray made = fromImage(QImage(from), &error);
		if (made.isEmpty())
			emit refused(error);
		else
			emit changeAsked(Colours, made, tr("Other colours"));
	});
	fill();
}

void ColoursView::fill()
{
	delete grid_;
	grid_ = nullptr;
	const int row = through_->currentRow();
	through_->clear();
	for (QPushButton *b : {change_, save_, replace_, mix_})
		b->setEnabled(world_ && !world_->media(Colours).isEmpty());
	if (!world_)
		return;
	grid_ = new PaletteGrid(world_->shapes().palette());
	grid_->setCurrent(current_);
	holder_->layout()->addWidget(grid_);
	auto tell = [this] {
		const QRgb c = world_->shapes().palette().color(current_);
		about_->setText(tr("Colour %1: red %2, green %3, blue %4, each of 63. Fades and storms are worked out from these.").arg(current_)
			.arg(qRed(c) * 63 / 255).arg(qGreen(c) * 63 / 255).arg(qBlue(c) * 63 / 255));
	};
	connect(grid_, &PaletteGrid::chosen, this, [this, tell](int i) {
		current_ = i;
		tell();
	});
	tell();
	auto add = [&](const QString &name, int index) {
		auto *item = new QListWidgetItem(QIcon(QPixmap::fromImage(mixed(index))), name, through_);
		item->setData(Qt::UserRole, index);
	};
	if (mixOf(-1) >= 0)
		add(tr("Invisible things"), -1);
	for (int i = 0; i < 256; i++)
		if (mixOf(i) >= 0)
			add(tr("Colour %1").arg(i), i);
	through_->setCurrentRow(std::max(0, row));
}

// The record: what an invisible thing makes of each colour; then for each colour the number of its table, or 255 for
// one that covers; and the tables, the first of them number 1 (port/asm/sdfdxf.cpp).
int ColoursView::mixOf(int index) const
{
	Flex f;
	if (!world_ || !f.setData(world_->media(Mixes), Mixes, nullptr) || f.count() < 1 || f.size(0) < 512)
		return -1;
	if (index < 0)
		return 0;
	const int m = uint8_t(f.data(0)[256 + index]), at = 256 + m * 256;
	return m == 255 || m == 0 || at + 256 > f.size(0) ? -1 : at;
}

QImage ColoursView::mixed(int index) const
{
	QImage out(256, 24, QImage::Format_RGB32);
	Flex f;
	f.setData(world_->media(Mixes), Mixes, nullptr);
	const int at = mixOf(index);
	for (int x = 0; x < 256; x++)
		for (int y = 0; y < 24; y++)
			out.setPixel(x, y, world_->shapes().palette().color(y < 12 ? x : uint8_t(f.data(0)[at + x])));
	return out;
}

QByteArray ColoursView::withColour(int index, const QColor &c) const
{
	QByteArray file = world_->media(Colours);
	// A file of 16-bit numbers is written as the other kind, which the editor reads.
	if (file.size() != 0x304 || index < 0 || index > 255)
		return QByteArray();
	const int v[] = {c.red(), c.green(), c.blue()};
	for (int k = 0; k < 3; k++)
		file[4 + index * 3 + k] = char((v[k] * 63 + 127) / 255);
	return file;
}

QByteArray ColoursView::withMix(int index, const QColor &c, double strength) const
{
	Flex f;
	const int at = mixOf(index);
	if (at < 0 || !f.setData(world_->media(Mixes), Mixes, nullptr))
		return QByteArray();
	const Palette &palette = world_->shapes().palette();
	QVector<QByteArray> records;
	for (int i = 0; i < f.count(); i++)
		records << f.record(i);
	for (int i = 0; i < 256; i++)
	{
		const QRgb under = palette.color(i);
		auto mix = [&](int a, int b) { return int(a * (1 - strength) + b * strength + 0.5); };
		const int r = mix(qRed(under), c.red()), g = mix(qGreen(under), c.green()), b = mix(qBlue(under), c.blue());
		int best = 0, least = INT_MAX;
		for (int k = 0; k < 256; k++)
		{
			const QRgb p = palette.color(k);
			const int dr = qRed(p) - r, dg = qGreen(p) - g, db = qBlue(p) - b, far = dr * dr * 3 + dg * dg * 4 + db * db * 2;
			if (far < least)
			{
				least = far;
				best = k;
			}
		}
		records[0][at + i] = char(best);
	}
	return buildFlex(f.bytes(), records, false);
}

QByteArray ColoursView::fromImage(const QImage &image, QString *error) const
{
	QVector<QRgb> colours;
	if (image.colorCount() == 256)
		colours = image.colorTable();
	else if (image.width() * image.height() == 256)
		for (int i = 0; i < 256; i++)
			colours << image.pixel(i % image.width(), i / image.width());
	QByteArray file = world_->media(Colours).left(4);
	if (colours.size() != 256 || file.size() != 4)
	{
		*error = tr("The image needs 256 pixels, or 256 colours of its own.");
		return QByteArray();
	}
	for (QRgb c : colours)
		for (int v : {qRed(c), qGreen(c), qBlue(c)})
			file += char((v * 63 + 127) / 255);
	return file;
}
