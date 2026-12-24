// Level 10, the train that does not stop and its station (Core/YRMetro.h): its shapes, and the level itself as the game runs it.
#pragma once

#include "Core/YRMetro.h"
#include "Mesh/YRStage.h"

namespace yr {
namespace mesh {

/** A car with only its emergency lights on; so the tunnel beside it. */
constexpr int kDim = 1;
/** One car, its rear end at x = 0, its floor at 0, the middle between its rails at z = 0. Without light. */
Piece BuildCar(const metro::Level& level, int car, int look);
void CarLight(const metro::Level& level, int car, int look, glow::Field& out);
/** One that goes by in the station, seen from the platform; `kind` 0 to 2. Lit from within already. */
constexpr int kPassers = 3;
Piece BuildPasser(const metro::Level& level, int kind);
/** One piece of the tunnel (Level::cuts), x from its middle; the train's floor at 0. */
Piece BuildBore(const metro::Level& level, int piece);
void BoreLight(const metro::Level& level, int piece, int look, glow::Field& out);
/** One 20 m part of a storey, its floor at 0. */
ChunkBuild BuildMetroChunk(const metro::Level& level, int storey, int chunk);
/** One flight of stairs, from the lower storey's floor. */
Piece BuildMetroStairs(const metro::Level& level, int stairs);
/** The whole station. */
void MetroLight(const metro::Level& level, glow::Field& out);
/** What glows by itself is lit by nothing else: every WindowGlass, in its own colour. */
void Glow(Piece& p, double light);

// ---- what moves on the train, each about the point it turns or slides from
Piece BuildStraps(int lean);          // a row of five, leaning so many degrees towards +x
constexpr double kStrapHigh = 1.93, kStrapOut = .62;
Piece BuildLeaf(bool second);         // half a door, its middle at x = 0
Piece BuildHandle();
/** Which of kSeatCloths a car's seats have. */
constexpr int kSeatCloths = 4;
int SeatsOf(const metro::Level& level, int car);
glow::V3 SeatCloth(int which);
Piece BuildReady();

} // namespace mesh

namespace stage { std::unique_ptr<Stage> MakeMetro(); }
} // namespace yr
