// A tab that shows and changes one or more of World::mediaPaths, the whole files of the game. It is filled when it is
// first seen, and again when one of its files changed.
#pragma once

#include <QShowEvent>
#include <QStringList>
#include <QWidget>

class World;

class FileView : public QWidget
{
	Q_OBJECT

public:
	using QWidget::QWidget;
	virtual QStringList paths() const = 0;
	void setWorld(const World *world)
	{
		world_ = world;
		again();
	}
	void reload(const QString &path)	// World::media changed
	{
		if (paths().contains(path))
			again();
	}

signals:
	void changeAsked(const QString &path, const QByteArray &file, const QString &what);
	void refused(const QString &why);
	void told(const QString &what);

protected:
	virtual void fill() = 0;
	// Fills it, now or when it is seen.
	void again()
	{
		stale_ = !isVisible() && world_;
		if (!stale_)
			fill();
	}
	void showEvent(QShowEvent *e) override
	{
		QWidget::showEvent(e);
		if (stale_)
		{
			stale_ = false;
			fill();
		}
	}
	const World *world_ = nullptr;

private:
	bool stale_ = false;
};
