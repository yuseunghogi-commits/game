// Level 8, the staircase without an end (Core/YRStairs.h): its shapes, and the level itself as the game runs it.
#pragma once

#include "Core/YRStairs.h"
#include "Mesh/YRStage.h"

namespace yr {
namespace mesh {

/** How a storey of a well looks once the ring is broken. */
constexpr int kWellFloor = 1, kWellTop = 2, kWellOut = 4;
/** One 20 m part of a storey, its floor at 0; without light. */
ChunkBuild BuildStairsChunk(const stairs::Level& level, int storey, int chunk);
/** One storey of a well, from its landing to under the next; its floor at 0. */
Piece BuildWellStorey(const stairs::Level& level, int well, int storey, int look = 0);
constexpr uint32_t kCanLooks = 5;
Piece BuildCan(uint32_t look);
glow::V3 CanColour(uint32_t look);
/** What stands in the way of the light, and the lamps: the whole building once, and the wells a little beyond. */
void StairsLight(const stairs::Level& level, glow::Field& out);
/** The light of the way out alone, about its own storey at 0. */
void StairsOutLight(const stairs::Level& level, int storey, glow::Field& out);

} // namespace mesh

namespace stage { std::unique_ptr<Stage> MakeStairs(); }
} // namespace yr
