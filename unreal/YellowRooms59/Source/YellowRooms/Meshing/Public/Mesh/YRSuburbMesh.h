// Meshes and collision of Level 6, Fennel Rise (Core/YRSuburb.h), one chunk of its map at a time.
#pragma once

#include "Core/YRSuburb.h"
#include "Mesh/YRPlanMesh.h"

namespace yr {
namespace mesh {

/** Everything of a chunk but what moves: the flags of its letter boxes and the two front doors. */
ChunkBuild BuildSuburbChunk(const suburb::Level& level, int chunk);

/** The flag of a letter box, lying (0) to standing (1). In the level's own coordinates. */
Piece BuildSuburbFlag(const suburb::Level& level, int box, double up);
/** Those of several letter boxes in one piece, each as far up as `up` has it. */
Piece BuildSuburbFlags(const suburb::Level& level, const std::vector<int>& boxes, const std::vector<double>& up);
/** The front door of the house with rooms (`in`) or of its other half: alike from the street, down to the hinges. Both open inwards. */
DoorLeaf BuildSuburbDoor(const suburb::Level& level, bool in);

/** Where the lawn lies: a little below all that is trodden. */
constexpr double kLawnDepth = .03;

} // namespace mesh
} // namespace yr
