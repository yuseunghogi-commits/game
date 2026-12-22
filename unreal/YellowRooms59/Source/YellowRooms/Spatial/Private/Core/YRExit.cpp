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
bool Same(ColumnNo a, ColumnNo b) { return a.letter == b.letter && a.number == b.number; }

/** Another number, different on both dials. */
ColumnNo Elsewhere(const World& w, uint32_t h, ColumnNo code) {
  ColumnNo d;
  d.letter = (code.letter + 1 + static_cast<int>(h % static_cast<uint32_t>(Letters(w) - 1))) % Letters(w);
  d.number = (code.number + static_cast<int>((h >> 12) % static_cast<uint32_t>(Numbers(w) - 1))) % Numbers(w) + 1;
  return d;
}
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
  w.exit.dials = Elsewhere(w, Hash(w.seed, pick, 102), ExitCode(w));
  LightExit(w, w.exit.region, w.Region(w.exit.region).content);
}

ExitPart ExitAim(const World& w, double ex, double ey, double ez, double dx, double dy, double dz) {
  using namespace exitdoor;
  if (!HasExit(w) || w.exit.open) return ExitPart::None;
  const ExitDoor d = ExitDoorOf(w);
  const double off = (ex - d.x) * d.nx, len = std::sqrt(dx * dx + dy * dy + dz * dz), into = -dx * d.nx / (len > 0 ? len : 1);
  if (off <= 0 || into < 1e-6 || off / into > kReach) return ExitPart::None;
  const double t = off / into / len, y = ey + dy * t, a = (ez + dz * t - d.z) * -d.nx;
  if (y > kPaintLow && y < kPaintHigh) {
    if (std::abs(a - kLetterAt) < kLetterHalf + 0.02) return ExitPart::Letter;
    if (std::abs(a - kNumberAt) < kNumberHalf + 0.02) return ExitPart::Number;
  }
  return y > kLeverLow && y < kLeverHigh && a > kLeverFrom && a < kLeverTo ? ExitPart::Lever : ExitPart::None;
}

bool TurnExitDial(World& w, ExitPart dial, int step) {
  if (!HasExit(w) || w.exit.open || (dial != ExitPart::Letter && dial != ExitPart::Number)) return false;
  const auto round = [step](int at, int n) { return ((at + step) % n + n) % n; };
  if (dial == ExitPart::Letter) w.exit.dials.letter = round(w.exit.dials.letter, Letters(w));
  else w.exit.dials.number = round(w.exit.dials.number - 1, Numbers(w)) + 1;
  return true;
}

bool TryExit(World& w) {
  if (!HasExit(w) || w.exit.open) return false;
  const ColumnNo code = ExitCode(w);
  if (Same(w.exit.dials, code)) return w.exit.open = true;
  ++w.exit.tries;
  w.exit.dials = Elsewhere(w, Hash(w.seed, static_cast<uint32_t>(w.exit.tries), 103), code);
  return false;
}

bool PastExit(const World& w, double x, double z) {
  if (!HasExit(w) || !w.exit.open) return false;
  const ExitDoor d = ExitDoorOf(w);
  const double in = (d.x - x) * d.nx;
  return in > 0.05 && in < exitdoor::kDepth && std::abs(z - d.z) < exitdoor::kLeafHalf;
}

ColumnNo ExitSpin(const World& w, ColumnNo tried, double t) {
  constexpr int kTicks = 14;
  int left = kTicks;
  for (double at = 0.20; left > 0 && t >= at; --left) at += 0.022 + 0.0036 * (kTicks - left);
  if (left == kTicks) return tried;
  const int letters = 2 * w.grid.cols, numbers = w.grid.rows;
  ColumnNo out = w.exit.dials;
  out.letter = ((out.letter - left) % letters + letters) % letters;
  out.number = (out.number - 1 + left) % numbers + 1;
  return out;
}

double ExitSwing(double t) {
  const double k = std::max(0.0, std::min(1.0, (t - kExitSwingFrom) / (kExitSwingTo - kExitSwingFrom)));
  return k * k * (3 - 2 * k);
}

std::string ColumnText(ColumnNo n) { return std::string(1, static_cast<char>('A' + n.letter)) + std::to_string(n.number); }

} // namespace yr
