// All of the usecode as one JSON document, to read or process outside the editor.
//
//     {
//       "format": "u8edit-usecode", "version": 1,
//       "sha1": "...",                       // of the whole usecode file, as loaded
//       "summary": {"classes": 516, "routines": 1578, "lifted": 1562, "regenerated": 1545},
//       "classes": [
//         {
//           "id": 330, "name": "STALAG",
//           "kind": "shape", "number": 330,  // or "npc" (1024 + n), "egg" (1151 + quality)
//           "size": 1234,                    // bytes in its flex record
//           "record": "<base64>",            // the record itself: header, event table, code
//           "events": [{"event": 1, "name": "use", "offset": 291}],
//           "assembly": "class 330 ...",     // ucasm text; assembles back to "record" exactly
//           "routines": [
//             {"name": "use", "start": 291, "end": 400, "lifted": true, "frame": 2,
//              "regenerates": true,          // lifted: the code generator gives the shipped bytes
//              "text": "..."},               // C-like when lifted, assembly when not
//             {"name": "func_01a2", ..., "lifted": false, "why": "...", "text": "..."}
//           ]
//         }
//       ]
//     }
//
// Offsets are in the class's code (its record after the 12 byte header), as everywhere else.
#pragma once

#include <QByteArray>
#include <QString>

#include <functional>

class Usecode;

namespace Ucexport
{

struct Stats
{
	int classes = 0;
	int routines = 0;
	int lifted = 0;
	int regenerated = 0;
};

// The document, indented. progress (if set) is told after each class and returns false to stop,
// which gives an empty result with *error set.
QByteArray toJson(const Usecode &usecode, Stats *stats, QString *error,
	const std::function<bool(int done, int total)> &progress = {});

}
