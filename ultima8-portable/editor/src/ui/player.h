// Plays a WAV with what the computer has for it: Windows itself, macOS's afplay, or one of the usual
// programs on Linux. Qt Multimedia would be one more thing to install with the editor.
#pragma once

#include <QByteArray>
#include <QObject>

#include <memory>

class QProcess;
class QTemporaryFile;

class Player : public QObject
{
	Q_OBJECT

public:
	explicit Player(QObject *parent = nullptr);
	~Player() override;
	// False, with why, when there is nothing to play it with.
	bool play(const QByteArray &wav, QString *error);
	void stop();

private:
	std::unique_ptr<QTemporaryFile> file_;
	QProcess *process_ = nullptr;
};
