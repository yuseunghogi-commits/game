// Meshes and collision of Level 7, Marram Baths (Core/YRPools.h), one chunk of its map at a time.
#pragma once

#include "Core/YRPools.h"
#include "Mesh/YRPlanMesh.h"

namespace yr {
namespace mesh {

ChunkBuild BuildPoolsChunk(const pools::Level& level, int chunk);
/** What is under all of the map: the floor under the water, but for the steps that lead on. */
std::vector<TurnedBox> PoolsGround(const pools::Level& level);

/** How finely the water is divided (m): it carries its ripples in its corners. */
constexpr double kWaterGrid = 0.6;

} // namespace mesh
} // namespace yr
