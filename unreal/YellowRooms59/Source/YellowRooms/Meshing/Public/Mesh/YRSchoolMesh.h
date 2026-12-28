// Meshes and collision of Level 4, Starling Lane School (Core/YRSchool.h), one chunk of its map at a time.
#pragma once

#include "Core/YRSchool.h"
#include "Mesh/YRPlanMesh.h"

namespace yr {
namespace mesh {

/** `minutes`: what every clock on a wall shows (school::kStopped). */
ChunkBuild BuildSchoolChunk(const school::Level& level, int chunk, int minutes);
/** Round the opening where stairs go down, while they are there; in the level's own coordinates, as what follows. */
Piece BuildStairsFrame(const school::Level& level, int stairs);
/** What is there while they are somewhere else: the end of a corridor, with what one runs into. */
ChunkBuild BuildStairsBlank(const school::Level& level, int stairs);
/** The works of the clock: the great dial and its hands at `shown`, and the wheels behind it, standing still. */
Piece BuildSchoolClock(const school::Level& level, double shown);
constexpr double kBigDial = 1.2; // m from its middle to its rim
/** Where the hands of a clock stand (radians from the top, clockwise) so many minutes after six in the morning. */
double HourHand(double minutes);
double MinuteHand(double minutes);
/** What the subjects on a timetable are coloured with. */
constexpr int kSubjects = 6;

} // namespace mesh
} // namespace yr
