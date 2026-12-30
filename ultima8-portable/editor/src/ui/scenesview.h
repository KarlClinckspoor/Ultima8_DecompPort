// The Scenes tab: cutscenes as lists of steps (data/scene.h), made into usecode as they are changed.
#pragma once

#include <QMap>
#include <QWidget>

#include <functional>

#include "data/scene.h"

class Editor;
class QCheckBox;
class QComboBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QToolButton;
class QVBoxLayout;
class Usecode;

class ScenesView : public QWidget
{
	Q_OBJECT

public:
	explicit ScenesView(Editor *editor, QWidget *parent = nullptr);
	// The usecode changed, or another game was opened.
	void reload();
	// Items were changed: who is where, and the eggs.
	void itemsChanged();
	// Takes in what is being typed; false when a scene has something wrong and is not in the usecode.
	bool finish();
	// A place was chosen on the map (pickPlace).
	void placePicked(int map, int x, int y, int z);

	// Gives up what was typed and could not be made, and shows the scene as it was.
	void discard();
	// The window is closing: nothing is looked at any more.
	void leave();

	const Scene &scene() const { return scene_; }
	int step() const;
	void showScene(int classId, int step = 0);
	// One of the game's own, by where its routine starts.
	void showPlayed(int classId, int start, int step = 0);
	// A new scene in the first free class; its class, or -1.
	int newScene();
	void deleteScene();
	// Adds a step after the one shown, filled in from the steps before it.
	void addStep(SceneStep::Kind kind);
	void moveStep(int by);
	void copyStep();
	void removeStep();
	void setStep(int index, const SceneStep &step);
	void setOnce(bool once);
	QString state() const;
	// A step in words: "Devon walks to 11775, 7167, 48".
	QString describe(const SceneStep &step) const;

	// A script of the running game: its class, how far its code is, and its item.
	struct Script
	{
		int classId, offset, item;
	};
	// Which run now; played: the usecode the game was started with (null: none runs). Marks the step.
	void setRunning(const QVector<Script> &scripts, const Usecode *played);
	// The scene the running game plays and its step, in words; empty for none.
	QString runningText() const { return runningText_; }
	int runningStep() const { return running_.classId == scene_.classId && running_.start == scene_.routine ? running_.step : -1; }

	// The scene the editor itself plays (ScenePreview) and its step, marked in the list; -1: none.
	void setPreviewed(int classId, int routine, int step);

signals:
	// Play the scene on the map, from this step.
	void playAsked(int step);
	// Choose a place on a map (-1: the one shown), with this shape at the pointer.
	void pickPlace(int map, int shape, int frame);
	void goToItem(int map, int item);
	void showUsecode(int classId);

protected:
	bool eventFilter(QObject *o, QEvent *e) override;
	void showEvent(QShowEvent *e) override;

private:
	const World *world() const;
	// Makes the scene's usecode; false with what is wrong shown.
	bool commit(const QString &what);
	void fillScenes();
	void fold();
	bool folded_ = true;
	void fillSteps(int row);
	void buildForm();
	void showState();
	void changed(const QString &what, const std::function<void(SceneStep &)> &change);
	QString who(int npc) const;
	QString who(const SceneStep &s) const { return s.who >= 0 ? who(s.who) : s.by; }
	void present(int step);
	bool own() const { return scene_.routine >= 0; }
	QComboBox *whoBox(int now, const std::function<void(SceneStep &, int)> &set);
	QSpinBox *number(int now, int min, int max, const std::function<void(SceneStep &, int)> &set);
	// The map the scene plays on, as far as is known: its egg's, or where the Avatar was placed.
	int mapAt(int step) const;
	void readCast();
	void showRunning();

	// A scene as the running game has it, and where its steps are in the code.
	struct Placed
	{
		QByteArray record;
		Scene scene;
		QVector<int> starts;
		int first = 0, end = 0;
		bool known = false;
	};
	const Placed *placed(int classId, int offset, const Usecode &played);
	QMap<QPair<int, int>, Placed> placed_;
	struct
	{
		int classId = -1, start = -1, step = -1, count = 0;
		QString says;
		bool changed = false;	// here, since the game was started
	} running_;
	QString runningText_;
	QLabel *live_;
	struct
	{
		int classId = -1, routine = -1, step = -1;
	} previewed_;
	QVector<QPushButton *> plays_;

	Editor *editor_;
	Scene scene_;
	bool made_ = true;	// the scene shown is what the usecode has
	bool committing_ = false;
	QByteArray fontsOf_;		// the game folder whose letters Scenes has
	bool filling_ = false;
	bool byHand_ = false;	// its class was changed in Source
	int badStep_ = -1;
	QString problem_;
	int nth_ = -1;		// of the game's own scene shown
	// The game's own scenes of each class, and the class they were found in.
	QMap<int, QPair<QByteArray, QVector<Scenes::Played>>> played_;
	QMap<int, int> cast_;	// characters and their maps
	QMap<int, QString> names_;
	bool castStale_ = true;
	bool pickEgg_ = false;	// the place being picked is the egg's

	QListWidget *list_;
	QPushButton *delete_;
	QWidget *page_;
	QLineEdit *name_;
	QCheckBox *once_;
	QCheckBox *if_;
	QSpinBox *ifFlag_;
	QComboBox *ifValue_;
	QListWidget *steps_;
	QVector<QToolButton *> stepButtons_;
	QVBoxLayout *formPlace_;
	QWidget *form_ = nullptr;
	QPlainTextEdit *text_ = nullptr;
	QLabel *state_;
	QPushButton *goEgg_;
	QPushButton *putEgg_;
	QWidget *when_;		// name and conditions: only of the editor's scenes
};
