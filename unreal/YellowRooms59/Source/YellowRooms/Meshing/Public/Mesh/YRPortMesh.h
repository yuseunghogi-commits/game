// Level 11, the airport (Core/YRPort.h): its shapes, and the level itself as the game runs it.
#pragma once

#include "Core/YRPort.h"
#include "Mesh/YRStage.h"

namespace yr {
namespace mesh {

/** What there is outside, as it is seen: one of port::kTones. */
glow::V3 SkyOf(int tone);
/** One 20 m part of a storey, its floor at 0; what lies behind the gates is left out. */
ChunkBuild BuildPortChunk(const port::Level& level, int storey, int chunk);
/** Is the floor of a room (Level::storeys, its shape; -1: none) carpet? */
bool PortSoft(const port::Level& level, int storey, int shape);
Piece BuildPortStairs(const port::Level& level, int stairs);
/** Both storeys, with one of the lights outside. */
void PortLight(const port::Level& level, int tone, glow::Field& out);

/** Behind a gate, in its own measure: x away from the pier, z to the left of that. All of them are alike,
    but for the one that is called: at the end of that an aircraft stands with its door open. */
Piece BuildBridge(bool called);
void BridgeLight(glow::Field& out);

/** The ground outside with what stands on it, and the building seen from there: squares of 60 m. It shines by itself. */
constexpr int kOutWide = 12, kOutLong = 8, kOutdoors = kOutWide * kOutLong;
constexpr double kOutEach = 60;
/** The lower corner of one. */
plan::P2 OutCorner(int square);
bool OutAny(const port::Level& level, int square);
Piece BuildOutside(const port::Level& level, int square, int tone);

/** What stands still about the belts, upper storey's floor at kUp: the chutes, the islands with the desks, the long belt
    below in kLongParts, the parting with its cage and the way out, the belt back, the rounds. */
constexpr int kLongParts = 3;
constexpr int kBeltParts = port::kLines * 2 + kLongParts + 2 + 3;
Piece BuildBeltPart(const port::Level& level, int part);
/** Where one is: the middle of it, and how far it reaches. */
plan::P2 BeltPartAt(const port::Level& level, int part, double* reach, int* storey);
Piece BuildWalk(const port::Level& level, int walk);

/** What runs in them: rows of plates or a ribbed belt that moves on by one of its own ribs and starts again. */
struct Runner {
  drift::V3 at;              // where its mesh is measured from
  drift::V3 way;             // it goes this way, or
  bool round = false;        // turns about `at`, +x towards +z
  double pitch = .5;         // by this much, m or radians, and then starts again
  double step = .5;          // m the belts have gone by then
  plan::P2 mid;              // for whoever asks how far away it is
  double reach = 20;
  int storey = 0, walk = -1; // of the people's own, if it is one of those
  int loop = -1;             // one plate by itself, where a round goes from straight to bent:
  double joint = 0;          // this far round it
};
std::vector<Runner> Runners(const port::Level& level);
/** Its mesh, from Runner::at, not lit. */
Piece BuildRunner(const port::Level& level, int runner);

/** Baggage of so many kinds, standing on y = 0 with x where it is going. */
constexpr int kBagLooks = 12;
Piece BuildBag(int look);
/** Half as thick as it is where it lies flat on a belt, its x upwards; 0 for what stands there too. */
double BagLies(int look);
/** What rolls up before an opening, from its foot in the middle: x across it, seen from +z. */
Piece BuildShutter(double wide, double high);
/** What bars the way out, from where it turns: x along it. */
constexpr double kPaddleLong = 1.5;
Piece BuildPaddle();
/** The lamps on the frame over the belt, dark. */
Piece BuildReaderLamps();
/** What blinks while a flight is called, over a face that shines all the time: from its middle, seen from +z. Over a gate, or on a sign. */
Piece BuildCallLight(bool sign);

} // namespace mesh

namespace stage { std::unique_ptr<Stage> MakePort(); }
} // namespace yr
