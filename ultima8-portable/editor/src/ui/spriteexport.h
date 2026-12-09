// The sprite export (--export-sprites): an actor shape's frames as the game draws them, for
// each action, direction and step, lined up on one canvas per shape so that every view puts
// the shape's hot spot (the actor's screen position) on the same pixel. For rebuilding 3D
// models from the sprites (U8SpritesTo3D).
//
// For each shape it writes, under dir/shape_NNNN/:
//   shape.json       the canvas, the hot spot, the TYPEFLAG box, the projection, every frame's
//                    size and hot spot, and every action's steps for each direction
//   frames/FFF.png   each frame of the shape as stored (RGBA, alpha 0 where it skips)
//   views/AA_name/dD_sSS.png
//                    step SS of action AA in direction D, mirrored when the step says so,
//                    on the shape's canvas
//   sheets/AA_name.png
//                    the action's views, a row a direction and a column a step, at 2x, with
//                    the hot spot marked (for looking at, not for measuring)
//   sheets/frames.png every stored frame, on the canvas, 16 to a row
#pragma once

#include <QString>
#include <QVector>

class QTextStream;

namespace SpriteExport
{

struct Options
{
	QVector<int> shapes;	// empty: shape 1, the Avatar
	int sheetScale = 2;
};

// Reads STATIC from the game folder, writes the export to dir (made if missing) and a line a
// shape to report. False, with why, on failure.
bool write(const QString &gameDir, const QString &dir, const Options &options, QTextStream &report, QString *error);

}
