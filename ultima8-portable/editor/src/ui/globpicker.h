// Every glob (GLOB.FLX) as a picture of what it puts down, to place one on the map or give it to
// the selected glob egg.
#pragma once

#include <QAbstractListModel>
#include <QHash>
#include <QPixmap>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListView;
class QPushButton;
class QSpinBox;
class QTimer;
class World;

class GlobModel : public QAbstractListModel
{
	Q_OBJECT

public:
	enum Order { ByNumber, MostUsed, MostItems };

	explicit GlobModel(QObject *parent = nullptr) : QAbstractListModel(parent) {}
	void setWorld(const World *world);
	// Lists the globs that hold items and match text: a glob's number, shape:N for those holding
	// that shape, or part of the name of a shape they hold.
	void fill(const QString &text, Order order);
	// The shapes' pictures changed.
	void forgetPictures() { icons_.clear(); }
	int rowCount(const QModelIndex &parent = QModelIndex()) const override;
	QVariant data(const QModelIndex &index, int role) const override;
	int globAt(int row) const { return row >= 0 && row < globs_.size() ? globs_[row] : -1; }
	int rowOf(int glob) const { return globs_.indexOf(glob); }
	int uses(int glob) const { return uses_.value(glob); }

private:
	const World *world_ = nullptr;
	QVector<int> globs_;
	QHash<int, int> uses_;
	mutable QHash<QByteArray, QPixmap> icons_;	// by what the glob holds
};

class GlobPicker : public QWidget
{
	Q_OBJECT

public:
	explicit GlobPicker(QWidget *parent = nullptr);
	void setWorld(const World *world);
	// Shows this glob; cleared filters if they hide it.
	void showGlob(int glob);
	int glob() const { return glob_; }
	// All that are chosen (Ctrl or Shift and click): painting puts down one of them by chance.
	QVector<int> globs() const { return chosen_; }
	void choose(const QVector<int> &globs);
	int paintHeight() const;
	void setPaintHeight(int height);
	bool paintReplaces() const;
	void setPaintReplaces(bool on);
	// Painting began or ended on the map.
	void setPainting(bool on);
	// The glob egg that Use would change, or -1.
	void setEgg(int map, int egg);
	// Items or globs changed: count again soon, if the window is open.
	void changed();
	void shapesChanged();
	const GlobModel *model() const { return model_; }
	void setFilter(const QString &text);

signals:
	void placeRequested(int glob);
	void paintRequested(bool on);
	// Other globs were chosen, or another height or rule.
	void paintChanged();
	void useRequested(int glob);
	void editRequested(int glob);
	void newRequested();

protected:
	void showEvent(QShowEvent *) override;

private:
	void refill();
	void updateInfo();

	const World *world_ = nullptr;
	GlobModel *model_;
	QLineEdit *filter_;
	QComboBox *order_;
	QListView *list_;
	QLabel *count_;
	QLabel *info_;
	QPushButton *place_;
	QPushButton *paint_;
	QSpinBox *height_;
	QCheckBox *keep_;
	QPushButton *use_;
	QPushButton *edit_;
	QTimer *later_;
	int glob_ = -1;
	QVector<int> chosen_;
	bool filling_ = false;
	int eggMap_ = -1, egg_ = -1;
};
