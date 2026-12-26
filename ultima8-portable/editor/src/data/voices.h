// The recordings characters speak with: SOUND/<language><shape>.FLX (E80.FLX: Hydros in English; 666 is
// the Guardian, who is nobody on the map). The game looks for these files itself, so one for a shape that
// has none gives it a voice.
//
// Record 0 of a file is its phrases, a NUL between them, and record n the recording of the nth. A line
// said is looked up as it begins: the first phrase it starts with is played, then what follows it is
// looked up the same way. A line with no phrase is shown as text; when only its rest has none, that rest
// is neither heard nor shown (playSpeech, sound/dsfxman.c; SpeechFlex, u8/flex/spchflex.c).
#pragma once

#include <QByteArray>
#include <QHash>
#include <QString>
#include <QVector>

class World;

namespace Voices
{

enum
{
	Rate = 11111,			// samples a second, of all the game's recordings but four of 11025
	MaxTexts = 32767,		// bytes all the texts of a file take: the game counts them in a signed word and never ends past that
	MaxPhrase = 255,		// bytes, with the NUL in the game's 256
	NoSpeaker = 666,		// the Guardian
	// A recording longer than FirstChunk is read in pieces, by a table of 32.
	FirstChunk = 0xfe00, NextChunk = 0x7f00, MaxSamples = FirstChunk + 30 * NextChunk,
};

struct Phrase
{
	QByteArray text;		// as the file has it (code page 437), with the spaces after it
	QByteArray sound;		// its record: a header of 32 bytes, then compressed samples

	bool operator==(const Phrase &o) const { return text == o.text && sound == o.sound; }
	// The text the game compares: without the spaces after it.
	QByteArray said() const;
	bool recorded() const { return sound.size() > 32; }
};

// "E80", from the file's name with or without folders; empty when it is not a speech file's.
QString nameOf(const QString &path);
QString fileName(const QString &name);		// "SOUND/E80.FLX"
int shapeOf(const QString &name);
QString nameFor(int shape, char language = 'E');

bool read(const QByteArray &file, QVector<Phrase> *out, QString *error);
// The file with these phrases. One with none has a phrase nobody says: the game cannot open an empty one.
QByteArray build(const QVector<Phrase> &phrases);

// Why the game could not find the text, or empty.
QString whyNot(const QByteArray &text);
// Puts a phrase in, or gives another recording to the one there is. A new one goes last, or before the
// first phrase it begins with, which would be found in its place. Returns where it is.
int put(QVector<Phrase> *phrases, const Phrase &phrase);
int indexOf(const QVector<Phrase> &phrases, const QByteArray &text);
// What their texts take in the file's first record (MaxTexts).
int textBytes(const QVector<Phrase> &phrases);

// What is heard of a line: the phrases played, in order, and the rest that is lost. No phrase: it is text.
struct Heard
{
	QVector<int> phrases;
	QByteArray lost;
};
Heard hear(const QVector<Phrase> &phrases, const QByteArray &line);

// ---- Sound: 8-bit samples, 0x80 for silence, one channel ----

bool decode(const QByteArray &record, QByteArray *samples, int *rate, QString *error);
// The record for samples at Rate. Lossless, but for one longer than a chunk's room (noise), made softer.
QByteArray encode(QByteArray samples);
// The length of a record's sound, in samples, without decoding it.
int samplesIn(const QByteArray &record);
QByteArray writeWav(const QByteArray &samples, int rate);
// Any WAV of plain samples (8 to 32 bits, or floating point), at any rate, its channels mixed in one, at
// Rate. even: made about as loud as the game's own voices.
bool readWav(const QByteArray &file, bool even, QByteArray *samples, QString *error);

// ---- Lines ----

struct Line
{
	int shape = -1;			// whose voice it has; -1: only known while the game runs
	int npc = -1;			// the character, when it is one
	QByteArray text;		// what of it is fixed, up to the first part made while the game runs
	bool whole = true;
	int classId = -1;
	int offset = 0;			// of its routine
	QString routine;
};
// What is said in the usecode, in class order.
QVector<Line> lines(const World &w);

}
