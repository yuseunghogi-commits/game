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
/** Its frame, in the level's own coordinates. */
Piece BuildHotelFrame(const hotel::Level& level);
/** What is there nearly all the time: wall, papered like the rest, with what one runs into. */
ChunkBuild BuildHotelBlank(const hotel::Level& level);

/** How a picture hangs while it is out of order (radians, its top to the right or left). */
double CrookedBy(int picture);

} // namespace mesh
} // namespace yr
