// Level 1's way out.
//
// The columns are numbered by their place: a letter for the line, a number for the row. The service
// corridors run between closed rooms where the columns are left out. One locked door there stands
// right in front of such a missing column, with a small keypad on the wall beside it. It opens on the
// number the missing column would have. Nothing in the level says so: it has to be worked out from the
// columns around it, so those are never numbered wrong.
#pragma once

#include "YRWorld.h"

namespace yr {

/** The number that goes with a column's place, whether or not a column stands there. `side`: -1 west, 1 east of the aisle. */
ColumnNo PlaceNumber(const World& w, int region, int side);
/** The number painted on a column. Now and then it is wrong, but never where the exit's could be read from. */
ColumnNo ColumnNumber(const World& w, int region, int side);

namespace exitdoor {
constexpr double kLeafHalf = 0.5, kLeafTop = 2.10; // the door (m)
constexpr double kDepth = 1.4;                     // of the dark behind it
} // namespace exitdoor

// The keypad (m): 4 x 6 keys under a display, on the wall on the door's north side, level with its lever.
namespace exitpad {
constexpr double kOff = 0.76;                      // its middle, from the door's
constexpr double kPadHalf = 0.082, kPadLow = 1.094, kPadHigh = 1.380, kPadThick = 0.030;
constexpr double kPitch = 0.034, kKeyHalf = 0.0145; // keys, from middle to middle, and half of one
constexpr double kEdge = 0.014, kScreenHigh = 0.040;
constexpr int kCols = 4, kRows = 6, kKeys = kCols * kRows;
constexpr int kDigit0 = 12, kClearKey = 22, kEnterKey = 23; // keys by number: A-L are 0-11, then 0-9, then these two
constexpr int kNone = -1;
constexpr int kMost = 3;                           // characters it takes
constexpr double kReach = 1.25;                    // the player's arm, and a bit
/** Which key is where, row by row from the top left. */
constexpr int kLayout[kKeys] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 14, 15, kClearKey, 16, 17, 18, 12, 19, 20, 21, kEnterKey};
/** The middle of a place in the layout: across from the pad's middle, to the right as one faces it, and up from the floor. */
constexpr double AcrossOf(int place) { return (place % kCols - (kCols - 1) / 2.0) * kPitch; }
constexpr double UpOf(int place) { return kPadHigh - 2 * kEdge - kScreenHigh - (place / kCols + 0.5) * kPitch; }
} // namespace exitpad

/** Where the door is: the middle of its foot on the wall, and the way it faces (nx = 1 east, -1 west). */
struct ExitDoor { double x = 0, z = 0, nx = 1; };

bool HasExit(const World& w);
ExitDoor ExitDoorOf(const World& w);
/** What the lock opens on. */
ColumnNo ExitCode(const World& w);
/** Put the exit at one of the places it can be. For a world that has just been made. */
void ChooseExit(World& w, uint32_t pick);

/** The key one would press, looking from (ex, ey, ez) along (dx, dy, dz); exitpad::kNone away from the pad. */
int ExitAim(const World& w, double ex, double ey, double ez, double dx, double dy, double dz);
enum class PadReply : uint8_t { Nothing, Typed, Cleared, Wrong, Open };
/** Press a key. The enter key tries what has been typed; a wrong number is cleared. */
PadReply PressExitKey(World& w, int key);
/** How long the pad takes no more keys after the latest wrong number (s): longer after every third. */
double ExitPause(const World& w);
/** What a key says: "A", "7", "C" (clear), "OK". */
std::string KeyText(int key);
/** Through the open door, into the dark. */
bool PastExit(const World& w, double x, double z);

// How it opens, for showing it (s after the right number). In step with S_YRExitOpen.
constexpr double kExitSwingFrom = 0.42, kExitSwingTo = 2.08;
/** How far the door stands open: 0 shut, 1 against the side. */
double ExitSwing(double t);
/** "K8" */
std::string ColumnText(ColumnNo n);

} // namespace yr
