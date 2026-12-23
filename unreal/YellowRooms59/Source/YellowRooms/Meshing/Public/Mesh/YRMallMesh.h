// Meshes and collision of Level 5, Tansy Cross (Core/YRMall.h), one chunk of its map at a time, in one of its four ages.
#pragma once

#include "Core/YRMall.h"
#include "Mesh/YRPlanMesh.h"

namespace yr {
namespace mesh {

/** Everything of a chunk but what may stand in the way and what moves. Its collision is the same in every age. */
ChunkBuild BuildMallChunk(const mall::Level& level, int chunk, int age);

/** What bars a way while mall::Barred says so: the grille, the roller or the boards. In the level's own coordinates. */
struct BarBuild { Piece piece; TurnedBox solid; };
BarBuild BuildMallBar(const mall::Level& level, mall::Bar what);
/** One leaf of the gate before the escalator, 0 or 1; both open away from whoever comes. */
DoorLeaf BuildMallGate(const mall::Level& level, int leaf);
/** Its two bolts, each let down (0) to drawn up (1). In the level's own coordinates. */
Piece BuildMallBolts(const mall::Level& level, double first, double second);
/** A handle, turned from 0 to 1; from the third age on it is brown with rust. In the level's own coordinates. */
Piece BuildMallHandle(const mall::Level& level, int which, double turned, int age);

/** How thick moss lies at a place in that age, 0 to 1 (the floor's; the walls' starts from it). */
double MossAt(const mall::Level& level, plan::P2 at, int age);

} // namespace mesh
} // namespace yr
