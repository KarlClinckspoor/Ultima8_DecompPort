// Plays a scene on the editor's map (data/sceneplay.h): the bar with its buttons, the clock, and what is heard. The
// world being edited is only read.
#pragma once

#include <QElapsedTimer>
#include <QFrame>
#include <QMap>
#include <QTimer>

#include <functional>
#include <memory>

#include "data/sceneplay.h"

class MapView;
class Player;
class QCheckBox;
class QLabel;
class QToolButton;

class ScenePreview : public QFrame
{
	Q_OBJECT

public:
	explicit ScenePreview(MapView *view, QWidget *parent = nullptr);
	~ScenePreview() override;
	// What a step does, in words.
	void setDescriber(std::function<QString(const SceneStep &)> says) { says_ = std::move(says); }
	// From this step, on the map it plays on, or map when that is not known. False with why it cannot.
	bool start(const World &world, const Scene &scene, int from, int map, QString *error);
	bool active() const { return play_ != nullptr; }
	bool paused() const { return paused_; }
	void setPaused(bool on);
	void stop();
	// So many thirtieths of a second at once.
	void advance(int ticks);
	const ScenePlay *play() const { return play_.get(); }
	const Scene &scene() const { return scene_; }
	QString text() const;
	void setSound(bool on);

signals:
	// The scene is seen on this map, which is to be shown.
	void mapNeeded(int map);
	void stepChanged(int classId, int routine, int step);
	void stopped();
	void backAsked();

private:
	void show_();
	void hear();
	void showText();

	MapView *view_;
	std::function<QString(const SceneStep &)> says_;
	const World *world_ = nullptr;
	std::unique_ptr<ScenePlay> play_;
	Scene scene_;
	int from_ = 0, map_ = -1, told_ = -2;
	bool paused_ = false, showing_ = false;
	QTimer timer_;
	QElapsedTimer clock_;
	qint64 gone_ = 0;		// ticks since clock_ was started
	Player *tune_;
	QVector<Player *> effects_;
	int nextEffect_ = 0;
	QMap<int, QByteArray> tunes_, sounds_;
	QString mute_;			// why nothing is heard
	QLabel *label_;
	QToolButton *pause_, *stop_;
	QCheckBox *sound_;
};
