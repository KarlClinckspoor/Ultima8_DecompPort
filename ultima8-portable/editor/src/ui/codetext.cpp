#include "ui/codetext.h"

#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QTextBlock>

class CodeMargin : public QWidget
{
public:
	explicit CodeMargin(CodeText *text) : QWidget(text), text_(text) {}

protected:
	void paintEvent(QPaintEvent *e) override { text_->paintMargin(e); }
	void mousePressEvent(QMouseEvent *e) override
	{
		const int line = e->button() == Qt::LeftButton ? text_->lineAt(int(e->position().y())) : 0;
		if (line)
			emit text_->marginClicked(line);
	}

private:
	CodeText *text_;
};

CodeText::CodeText(QWidget *parent) : QPlainTextEdit(parent)
{
	margin_ = new CodeMargin(this);
	connect(this, &QPlainTextEdit::blockCountChanged, this, &CodeText::place);
	connect(this, &QPlainTextEdit::updateRequest, this, [this](const QRect &r, int dy) {
		if (dy)
			margin_->scroll(0, dy);
		else
			margin_->update(0, r.y(), margin_->width(), r.height());
	});
	place();
}

int CodeText::marginWidth() const
{
	return fontMetrics().height() + fontMetrics().horizontalAdvance(QLatin1Char('0')) * qMax(3, int(QString::number(blockCount()).size())) + 8;
}

void CodeText::place()
{
	setViewportMargins(marginWidth(), 0, 0, 0);
	const QRect c = contentsRect();
	margin_->setGeometry(c.x(), c.y(), marginWidth(), c.height());
}

void CodeText::resizeEvent(QResizeEvent *e)
{
	QPlainTextEdit::resizeEvent(e);
	place();
}

void CodeText::changeEvent(QEvent *e)
{
	QPlainTextEdit::changeEvent(e);
	if (e->type() == QEvent::FontChange && margin_)
		place();
}

void CodeText::setMarks(const QHash<int, int> &marks)
{
	if (marks == marks_)
		return;
	marks_ = marks;
	QList<QTextEdit::ExtraSelection> all;
	for (auto m = marks_.cbegin(); m != marks_.cend(); ++m)
	{
		const QTextBlock b = document()->findBlockByNumber(m.key() - 1);
		if (!b.isValid() || !(m.value() & (Waits | Stopped | Called)))
			continue;
		QTextEdit::ExtraSelection s;
		s.cursor = QTextCursor(b);
		s.format.setBackground(m.value() & Stopped ? QColor(200, 170, 40, 90) : m.value() & Called ? QColor(80, 160, 90, 80) : QColor(70, 110, 170, 70));
		s.format.setProperty(QTextFormat::FullWidthSelection, true);
		all << s;
	}
	setExtraSelections(all);
	margin_->update();
}

int CodeText::lineAt(int y) const
{
	for (QTextBlock b = firstVisibleBlock(); b.isValid(); b = b.next())
	{
		const QRectF r = blockBoundingGeometry(b).translated(contentOffset());
		if (y >= r.top() && y < r.bottom())
			return b.blockNumber() + 1;
		if (r.top() > y)
			break;
	}
	return 0;
}

void CodeText::paintMargin(QPaintEvent *e)
{
	QPainter p(margin_);
	p.fillRect(e->rect(), palette().color(QPalette::AlternateBase));
	p.setRenderHint(QPainter::Antialiasing);
	p.setFont(font());
	const int h = fontMetrics().height();
	for (QTextBlock b = firstVisibleBlock(); b.isValid(); b = b.next())
	{
		const QRectF r = blockBoundingGeometry(b).translated(contentOffset());
		if (r.top() > e->rect().bottom())
			break;
		if (r.bottom() < e->rect().top())
			continue;
		const int mark = marks_.value(b.blockNumber() + 1);
		p.setPen(palette().color(QPalette::Disabled, QPalette::Text));
		p.drawText(QRectF(h, r.top(), margin_->width() - h - 5, h), Qt::AlignRight | Qt::AlignVCenter, QString::number(b.blockNumber() + 1));
		const QRectF at(2, r.top() + 1, h - 3, h - 3);
		if (mark & (Break | BreakIdle))
		{
			p.setPen(QPen(QColor(0xe0, 0x50, 0x48), 1.5));
			p.setBrush(mark & Break ? QBrush(QColor(0xe0, 0x50, 0x48)) : QBrush(Qt::NoBrush));
			p.drawEllipse(at.adjusted(1, 1, -1, -1));
		}
		if (mark & (Waits | Stopped | Called))
		{
			p.setPen(Qt::NoPen);
			p.setBrush(mark & Stopped ? QColor(0xff, 0xd8, 0x50) : mark & Called ? QColor(0x70, 0xd0, 0x80) : QColor(0x8f, 0xb8, 0xff));
			p.drawPolygon(QPolygonF({at.topLeft() + QPointF(at.width() * .25, 0), QPointF(at.right(), at.center().y()), at.bottomLeft() + QPointF(at.width() * .25, 0)}));
		}
	}
}
