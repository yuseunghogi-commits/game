#include "Core/YRExit.h"

#include "Core/YRBays.h"
#include "Core/YRGenerate.h"
#include "Core/YRRng.h"

#include <cmath>

namespace yr {

namespace {
bool Bays(const World& w) { return LevelOf(w).layout == Layout::Bays; }
/** A bay whose columns can be read. */
bool Readable(const World& w, int region) { return region >= 0 && w.Region(region).home != "service" && w.blackout.count(region) == 0; }
int Letters(const World& w) { return 2 * w.grid.cols; }
int Numbers(const World& w) { return w.grid.rows; }
} // namespace

ColumnNo PlaceNumber(const World& w, int region, int side) {
  const RegionState& r = w.Region(region);
  return {2 * r.i + (side > 0 ? 1 : 0), r.j + 1};
}

ColumnNo ColumnNumber(const World& w, int region, int side) {
  const ColumnNo right = PlaceNumber(w, region, side);
  const uint32_t h = Hash(w.seed, static_cast<uint32_t>(region * 2 + (side > 0 ? 1 : 0)), 92);
  if (h % 18 != 0) return right;
  const ColumnNo wrong{static_cast<int>((h >> 8) % static_cast<uint32_t>(Letters(w))), static_cast<int>((h >> 16) % static_cast<uint32_t>(Numbers(w))) + 1};
  if (!HasExit(w)) return wrong;
  // the exit's row and both of its bay's lines read true, and its number is nowhere to be found
  const RegionState& e = w.Region(w.exit.region);
  const auto tells = [&](ColumnNo c) { return c.number == e.j + 1 || c.letter / 2 == e.i; };
  return tells(right) || (wrong.number == e.j + 1 && wrong.letter / 2 == e.i) ? right : wrong;
}

bool HasExit(const World& w) { return w.exit.region >= 0; }

ExitDoor ExitDoorOf(const World& w) {
  if (!HasExit(w)) return {};
  // on the corridor's wall, level with the row of columns: the missing one is straight behind it
  const Rect& r = w.Region(w.exit.region).rect;
  return {r.Cx() + w.exit.side * bays::kCorridor / 2, r.Cz(), static_cast<double>(-w.exit.side)};
}

ColumnNo ExitCode(const World& w) { return HasExit(w) ? PlaceNumber(w, w.exit.region, w.exit.side) : ColumnNo(); }

void ChooseExit(World& w, uint32_t pick) {
  w.exit = ExitLock();
  if (!Bays(w)) return;
  std::vector<int> all, fair;
  for (const RegionState& r : w.regions) {
    if (r.home != "service" || HoldsPassage(w, r.index)) continue;
    all.push_back(r.index);
    // its row can be read next door, and its lines further along
    bool line = false;
    for (int j = 0; j < w.grid.rows; ++j) line = line || Readable(w, j * w.grid.cols + r.i);
    if (line && (Readable(w, w.Neighbour(r.index, -1, 0)) || Readable(w, w.Neighbour(r.index, 1, 0)))) fair.push_back(r.index);
  }
  const std::vector<int>& can = fair.empty() ? all : fair;
  if (can.empty()) return;
  const uint32_t h = Hash(w.seed, pick, 101);
  w.exit.region = can[(h >> 1) % can.size()];
  w.exit.side = h & 1 ? 1 : -1;
  LightExit(w, w.exit.region, w.Region(w.exit.region).content);
}

int ExitAim(const World& w, double ex, double ey, double ez, double dx, double dy, double dz) {
  using namespace exitpad;
  if (!HasExit(w) || w.exit.open) return kNone;
  const ExitDoor d = ExitDoorOf(w);
  const double off = (ex - d.x) * d.nx - kPadThick, len = std::sqrt(dx * dx + dy * dy + dz * dz), into = -dx * d.nx / (len > 0 ? len : 1);
  if (off <= 0 || into < 0.25 || off / into > kReach) return kNone;
  const double t = off / into / len, up = ey + dy * t, across = (ez + dz * t - (d.z - kOff)) * -d.nx;
  // the whole of a key's square counts, so that there is no dead ground between two of them
  const int col = static_cast<int>(std::floor(across / kPitch + kCols / 2.0)), row = static_cast<int>(std::floor((UpOf(0) + kPitch / 2 - up) / kPitch));
  return col < 0 || col >= kCols || row < 0 || row >= kRows ? kNone : kLayout[row * kCols + col];
}

PadReply PressExitKey(World& w, int key) {
  using namespace exitpad;
  if (!HasExit(w) || w.exit.open || key < 0 || key >= kKeys) return PadReply::Nothing;
  std::string& typed = w.exit.typed;
  if (key == kClearKey) { typed.clear(); return PadReply::Cleared; }
  if (key != kEnterKey) {
    if (static_cast<int>(typed.size()) >= kMost) return PadReply::Nothing;
    typed += key < kDigit0 ? static_cast<char>('A' + key) : static_cast<char>('0' + key - kDigit0);
    return PadReply::Typed;
  }
  if (typed.empty()) return PadReply::Nothing;
  const bool right = typed == ColumnText(ExitCode(w));
  typed.clear();
  if (right) { w.exit.open = true; return PadReply::Open; }
  ++w.exit.tries;
  return PadReply::Wrong;
}

double ExitPause(const World& w) { return w.exit.tries == 0 ? 0 : w.exit.tries % 3 == 0 ? 15 : 1.6; }

std::string KeyText(int key) {
  using namespace exitpad;
  if (key < 0 || key >= kKeys) return {};
  return key == kClearKey ? "C" : key == kEnterKey ? "OK" : std::string(1, static_cast<char>(key < kDigit0 ? 'A' + key : '0' + key - kDigit0));
}

bool PastExit(const World& w, double x, double z) {
  if (!HasExit(w) || !w.exit.open) return false;
  const ExitDoor d = ExitDoorOf(w);
  const double in = (d.x - x) * d.nx;
  return in > 0.05 && in < exitdoor::kDepth && std::abs(z - d.z) < exitdoor::kLeafHalf;
}

double ExitSwing(double t) {
  const double k = std::max(0.0, std::min(1.0, (t - kExitSwingFrom) / (kExitSwingTo - kExitSwingFrom)));
  return k * k * (3 - 2 * k);
}

std::string ColumnText(ColumnNo n) { return std::string(1, static_cast<char>('A' + n.letter)) + std::to_string(n.number); }

} // namespace yr
