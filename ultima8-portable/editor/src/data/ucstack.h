// How much of the interpreter's stack usecode takes. A process has 200 bytes of it (source/U8/INTER.H) and
// nothing in the game watches the end: past it lies whatever memory comes before the process.
#pragma once

#include <QByteArray>
#include <QHash>
#include <QString>
#include <QVector>

#include <functional>
#include <utility>

#include "data/ucasm.h"

class Usecode;

namespace Ucstack
{

constexpr int Size = 200;

struct Call
{
	int depth = 0;		// what is on the stack when it is made; the called routine's comes on top
	int classId = 0, start = 0;
};

// One routine by itself, from the first instruction of its code to its `end`.
struct Use
{
	int most = 0;		// the frame, the arguments being pushed, what a statement leaves behind
	bool grows = false;	// a loop leaves more on it at every turn
	QVector<Call> calls;
	QVector<Call> starts;	// processes it starts, each with a stack of its own: depth is what that begins with
};
Use routine(const QVector<Ucasm::Insn> &code, int from, int to, int classId);

// Every process the file can start, with the routines it calls.
class File
{
public:
	explicit File(const Usecode &u);

	struct Process
	{
		int bytes = 0;
		QString name;			// "class 330 use", "1404::15e7"
		QVector<QPair<int, int>> path;	// the routines on the stack at its deepest: class and start
	};
	// The one that takes the most.
	Process deepest() const;
	QVector<Process> over() const;	// all that take more than there is

private:
	int deep(QPair<int, int> routine, QVector<QPair<int, int>> *path) const;
	void each(const std::function<void(const Process &)> &f) const;

	QHash<QPair<int, int>, Use> uses_;
	QVector<QPair<Process, QPair<int, int>>> roots_;
	mutable QHash<QPair<int, int>, QPair<int, QVector<QPair<int, int>>>> known_;
	mutable QVector<QPair<int, int>> in_;
};

}
