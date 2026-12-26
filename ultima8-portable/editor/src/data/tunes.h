// The game's tunes (SOUND/MUSIC.FLX), as MIDI files and back. A tune is an XMIDI record: 120 ticks a second
// whatever its tempo says (which only tells the driver where the bars are), notes with their length in place of
// a note off, and a list of the instruments it uses, which the driver loads first.
//
// Tune n has two records: n for a Roland MT-32, n + 128 for an AdLib or Sound Blaster. Record 0 names the tunes;
// record 259 has the AdLib's instruments: all 128 of General MIDI, its drums from 31 to 87, and the game's own in
// other banks. The game stops with an error at one that is not there (Music::load_timbres).
#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QVector>

namespace Tunes
{

enum { TicksASecond = 120, Places = 128, AdLib = 128, Instruments = 259, MostBars = 99 };

struct Event
{
	int at = 0;		// ticks from the start
	QByteArray bytes;	// as in a MIDI file, with its status byte; FF and F0 ones whole, their length included
	int length = 0;		// of a note, in ticks
	bool note() const { return !bytes.isEmpty() && (uint8_t(bytes[0]) & 0xf0) == 0x90; }
	bool operator==(const Event &o) const { return at == o.at && bytes == o.bytes && length == o.length; }
};

bool readXmi(const QByteArray &record, QVector<Event> *out, QString *error);
QByteArray writeXmi(const QVector<Event> &events);
// A standard MIDI file: any division and tempo, one track or many.
bool readMidi(const QByteArray &file, QVector<Event> *out, QString *error);
QByteArray writeMidi(const QVector<Event> &events);

// Leaves out the drums the AdLib has no sound for; how many notes went.
int withoutMissingDrums(QVector<Event> *events);
// The instruments (bank << 8 | patch) that events ask for and record 259 has not.
QVector<int> missing(const QVector<Event> &events, const QByteArray &instruments);
// Its bars, from its tempo and time signatures. The game has room for 99 in its table of ways from one tune to another.
int bars(const QVector<Event> &events);
// Samples as Voices::writeWav wants them, with a plain synthesiser: to know a tune by, not what a sound card plays.
enum { RenderRate = 22050 };
QByteArray render(const QVector<Event> &events);
double seconds(const QVector<Event> &events);
// "intro" for tune 49, from record 0; by number, empty where it has none.
QStringList names(const QByteArray &record0);

}
