// Meshes and collision of Level 3, the Lily Bell Inn (Core/YRHotel.h), one chunk of its map at a time.
#pragma once

#include "Core/YRHotel.h"
#include "Mesh/YRPlanMesh.h"

namespace yr {
namespace mesh {

/** `keeper`: pictures that hang crooked for now. Lamps that are out only burn no longer; their mesh stays. */
ChunkBuild BuildHotelChunk(const hotel::Level& level, int chunk, const hotel::Keeper& keeper);

/** The dark wooden door of the way out; it opens away from whoever comes. */
DoorLeaf BuildHotelDoor(const hotel::Level& level);
/** Its frame, and the bar that lies across it; `drawn` 0 to 1: the bar stands up and the door is free. In the level's own coordinates, as what follows. */
Piece BuildHotelBolt(const hotel::Level& level, double drawn);
/** The lever that moves it, `over` 0 (in its place) to 1, and the row of bulbs: one burns for each thing that waits to be put right. */
constexpr int kBulbs = 12;
Piece BuildHotelLever(const hotel::Level& level, double over, int waiting);

/** How a picture hangs while it is out of order (radians, its top to the right or left). */
double CrookedBy(int picture);

} // namespace mesh
} // namespace yr
