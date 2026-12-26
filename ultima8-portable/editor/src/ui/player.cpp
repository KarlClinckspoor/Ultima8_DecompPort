#include "ui/player.h"

#include <QDir>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryFile>

#ifdef Q_OS_WIN
#include <windows.h>
#include <mmsystem.h>
#endif

Player::Player(QObject *parent) : QObject(parent)
{
}

Player::~Player()
{
	stop();
}

void Player::stop()
{
#ifdef Q_OS_WIN
	PlaySoundW(nullptr, nullptr, 0);
#endif
	if (process_)
	{
		process_->disconnect(this);
		process_->kill();
		process_->waitForFinished(1000);
		delete process_;
		process_ = nullptr;
	}
	file_.reset();
}

bool Player::play(const QByteArray &wav, QString *error)
{
	stop();
	file_ = std::make_unique<QTemporaryFile>(QDir::temp().filePath(QStringLiteral("u8edit-XXXXXX.wav")));
	if (!file_->open() || file_->write(wav) != wav.size() || !file_->flush())
	{
		*error = file_->errorString();
		return false;
	}
	const QString path = file_->fileName();
	file_->close();
#ifdef Q_OS_WIN
	if (PlaySoundW(reinterpret_cast<const wchar_t *>(QDir::toNativeSeparators(path).utf16()), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT))
		return true;
	*error = tr("Windows could not play it.");
	return false;
#else
	static const QVector<QStringList> programs = {{"afplay"}, {"pw-play"}, {"paplay"}, {"aplay", "-q"},
		{"ffplay", "-nodisp", "-autoexit", "-loglevel", "quiet"}, {"play", "-q"}};
	for (const QStringList &p : programs)
	{
		const QString program = QStandardPaths::findExecutable(p.first());
		if (program.isEmpty())
			continue;
		process_ = new QProcess(this);
		process_->setStandardOutputFile(QProcess::nullDevice());
		process_->setStandardErrorFile(QProcess::nullDevice());
		process_->start(program, p.mid(1) + QStringList(path));
		if (process_->waitForStarted(2000))
			return true;
		delete process_;
		process_ = nullptr;
	}
	*error = tr("No program to play it with was found (pw-play, paplay, aplay, ffplay or play). Save it as a WAV to hear it.");
	return false;
#endif
}
