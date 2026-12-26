// The films: the opening (STATIC/EINTRO.SKF) and the ending (ENDGAME.SKF).
//
// A film is a flex file. Record 0 is a list of events (frame, type, value: three words each, frame -1 ends
// it); the others are taken in order: a palette (type 1), a picture drawn over what is there (type 2), a
// text (type 17), a recording (type 13), or nothing, which only takes time. FlicPlayer (u8/flicplay.c)
// plays it; run() does what it does, without the waiting.
#pragma once

#include <QByteArray>
#include <QImage>
#include <QString>
#include <QVector>

#include "data/flex.h"

struct FilmMoment
{
	enum What { Picture, Palette, FadeOut, FadeIn, Flash, Unflash, Music, StopMusic, Sound, StopSound, Say, ClearText, Speed, Wait, End };
	int ms = 0;		// from the start
	What what = End;
	int value = 0;		// the record, the number of the tune or sound, frames a second, or the wait in ms
	int frame = 0;		// pictures drawn before it
};

class Film
{
public:
	enum { Width = 320, Height = 200, FadeMs = 1000 };

	bool load(const QByteArray &file, QString *error);
	const QVector<FilmMoment> &moments() const { return moments_; }
	int length() const { return moments_.isEmpty() ? 0 : moments_.last().ms; }
	int pictures() const { return pictures_; }
	// What is on the screen at a time. Going forward is quick; going back starts over.
	QImage at(int ms);
	// The words shown at a time when the game has no sound, or empty (code page 437).
	QByteArray caption(int ms) const;
	// The words that go with a recording.
	QByteArray words(int record) const;
	// The recording, in samples as Voices has them; empty when there is none. Films have theirs unpacked.
	QByteArray speech(int record, int *rate = nullptr) const;

	// ---- Other films ----
	// original's file with nothing in it: the game opens it and goes on at once. It must be there: without it
	// the game stops (FlicPlayer's constructor).
	static QByteArray nothing(const QByteArray &original);
	// Pictures one after the other, each for some seconds, between fades; with a tune when it is not 0.
	enum { MostPictures = 45 };
	static QByteArray slides(const QByteArray &original, const QVector<QImage> &pictures, int seconds, int tune, QString *error);

private:
	void run();
	void draw(int record);

	Flex flex_;
	QVector<FilmMoment> moments_;
	int pictures_ = 0;
	// The screen after the first done_ moments.
	int done_ = 0;
	QByteArray screen_;
	QByteArray palette_;	// 256 colours of three bytes, 0 to 63
	bool palettes_ = false;	// there was one before
	int fadeFrom_ = 0, fadeTo_ = 0, fadeAt_ = 0;	// -64: black, 64: white, 0: the palette's colours
};
