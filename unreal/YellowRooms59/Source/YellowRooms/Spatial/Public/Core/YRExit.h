// Level 1's way out.
//
// The columns are numbered by their place: a letter for the line, a number for the row. The service
// corridors run between closed rooms where the columns are left out. One locked door there stands
// right in front of such a missing column, and its lock has two dials painted like the columns. It
// opens on the number the missing column would have. Nothing in the level says so: it has to be
// worked out from the columns around it, so those are never numbered wrong.
#pragma once

#include "YRWorld.h"

namespace yr {

/** The number that goes with a column's place, whether or not a column stands there. `side`: -1 west, 1 east of the aisle. */
ColumnNo PlaceNumber(const World& w, int region, int side);
/** The number painted on a column. Now and then it is wrong, but never where the exit's could be read from. */
ColumnNo ColumnNumber(const World& w, int region, int side);

namespace exitdoor {
// the door (m), as one faces it: across from its middle to the right, and up
constexpr double kLeafHalf = 0.5, kLeafTop = 2.10;
constexpr double kPaintLow = 1.15, kPaintHigh = 1.75;        // the painted band, as on the columns
constexpr double kLetterAt = -0.22, kNumberAt = 0.14;        // middles of the two dials
constexpr double kLetterHalf = 0.09, kNumberHalf = 0.155;    // half their widths
constexpr double kLeverLow = 0.90, kLeverHigh = 1.12, kLeverFrom = 0.20, kLeverTo = 0.48;
constexpr double kDepth = 1.4;                               // of the dark behind it
constexpr double kReach = 1.9;                               // the player's arm, and a bit
} // namespace exitdoor

/** Where the door is: the middle of its foot on the wall, and the way it faces (nx = 1 east, -1 west). */
struct ExitDoor { double x = 0, z = 0, nx = 1; };

bool HasExit(const World& w);
ExitDoor ExitDoorOf(const World& w);
/** What the lock opens on. */
ColumnNo ExitCode(const World& w);
/** Put the exit at one of the places it can be, and turn its dials to something else. For a world that has just been made. */
void ChooseExit(World& w, uint32_t pick);

enum class ExitPart : uint8_t { None, Letter, Number, Lever };
/** What one would touch, looking from (ex, ey, ez) along (dx, dy, dz). */
ExitPart ExitAim(const World& w, double ex, double ey, double ez, double dx, double dy, double dz);
/** One notch on or back. False when there is nothing to turn. */
bool TurnExitDial(World& w, ExitPart dial, int step);
/** Pull the lever. The wrong number spins both dials away; true when the door opens. */
bool TryExit(World& w);
/** Through the open door, into the dark. */
bool PastExit(const World& w, double x, double z);

// How it moves, for showing it (s after the lever). In step with S_YRExitLocked and S_YRExitOpen.
constexpr double kExitSpinTime = 0.80, kExitSwingFrom = 0.42, kExitSwingTo = 2.08;
/** What the dials show while they run off: from the number tried to the one the lock now has. */
ColumnNo ExitSpin(const World& w, ColumnNo tried, double t);
/** How far the door stands open: 0 shut, 1 against the side. */
double ExitSwing(double t);
/** "K8" */
std::string ColumnText(ColumnNo n);

} // namespace yr
