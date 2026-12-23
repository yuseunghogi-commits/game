// Meshes and collision of Level 4, Starling Lane School (Core/YRSchool.h), one chunk of its map at a time.
#pragma once

#include "Core/YRSchool.h"
#include "Mesh/YRPlanMesh.h"

namespace yr {
namespace mesh {

/** `minutes`: what every clock on a wall shows (Clockwork::minutes). */
ChunkBuild BuildSchoolChunk(const school::Level& level, int chunk, int minutes);
/** One leaf of the way out, 0 or 1: a tall shutter; both open away from whoever comes. */
DoorLeaf BuildSchoolDoor(const school::Level& level, int leaf);
/** The works of the clock: the great dial and its hands at `shown`, the wheels behind it and the two hand wheels. In the level's own coordinates. */
Piece BuildSchoolClock(const school::Level& level, double shown);
constexpr double kBigDial = 1.2; // m from its middle to its rim
/** Where the hands of a clock stand (radians from the top, clockwise) so many minutes after six in the morning. */
double HourHand(double minutes);
double MinuteHand(double minutes);
/** What the subjects on a timetable are coloured with. */
constexpr int kSubjects = 6;

} // namespace mesh
} // namespace yr
