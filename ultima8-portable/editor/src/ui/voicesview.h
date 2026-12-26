// The Voices tab: what each character says, which of it is recorded, and the recordings themselves, to
// hear, add, replace and take out (data/voices.h).
#pragma once

#include <QHash>
#include <QMap>
#include <QWidget>

#include "data/voices.h"

class Editor;
class Player;
class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

class VoicesView : public QWidget
{
	Q_OBJECT

public:
	explicit VoicesView(Editor *editor, QWidget *parent = nullptr);
	// Another game, or its usecode or characters changed: read again when next shown.
	void reload();
	// Reads what is said now, if it is not up to date.
	void refresh();
	// Shows a voice file's speaker (E80), at a line or phrase when said is not empty.
	void showVoice(const QString &name, const QByteArray &said = QByteArray());
	QString voice() const { return name_; }

	// The recording said with the text, from a WAV file; false after saying why (problem).
	bool setRecording(const QString &name, const QByteArray &text, const QString &wav, bool even = true);
	bool removeRecordings(const QString &name, const QVector<QByteArray> &texts);
	bool saveRecording(const QString &name, const QByteArray &text, const QString &wav);
	QString problem() const { return problem_; }

	QTreeWidget *speakers() const { return speakers_; }
	QTreeWidget *said() const { return lines_; }
	QLineEdit *text() const { return text_; }

signals:
	void showUsecode(int classId, int offset);

protected:
	void showEvent(QShowEvent *) override;
	void resizeEvent(QResizeEvent *e) override;

private:
	struct Speaker
	{
		QString called;
		QVector<int> lines;	// of all_
		bool character = false;
	};
	void fillSpeakers();
	void filterSpeakers();
	void fillLines();
	void filterLines();
	void selected();
	void about();
	QVector<Voices::Phrase> phrases(const QString &name) const;
	bool fail(const QString &why);
	QByteArray textNow() const;
	// The recordings of the selected row: a phrase's, or all of a line's.
	QVector<int> chosen() const;

	Editor *editor_;
	Player *player_;
	bool stale_ = true;
	QVector<Voices::Line> all_;
	QMap<QString, Speaker> who_;		// by file name
	QString name_;				// the one shown
	QString problem_;
	QLineEdit *findSpeaker_, *findLine_, *text_;
	QCheckBox *things_, *recorded_, *even_;
	QTreeWidget *speakers_, *lines_;
	QLabel *title_, *about_;
	QPushButton *play_, *stop_, *add_, *save_, *remove_, *code_;
};
