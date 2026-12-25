// Level 1's meshes and collision: a concrete building, part car park and part warehouse (YRBays).
//
// The structure (floor, slab, beams, columns with their numbers, stall lines, pipes, and the marks years
// have left on them) follows from the region's place in the building and is the same after every
// rebuild. Walls, crates, cars and which tubes are lit come from the region's content. Every part of the
// building was finished, and has aged, in its own way (FinishOf): walls take the finish of the part they
// face, so the two sides of one wall may differ. The heads over openings are worked out from the walls:
// wherever a wall line between two areas is interrupted there is a doorway or a gate.
#include "Core/YRBays.h"
#include "Core/YRExit.h"
#include "YRMeshParts.h"

#include <utility>

namespace yr {
namespace mesh {

using namespace parts;
using namespace bays;

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kBeamHalf = 0.22, kRibHalf = 0.18;
constexpr double kBandLow = 1.15, kBandHigh = 1.75; // the painted band on a column
constexpr double kCharW = 0.2;                      // one character of a column's number
constexpr double kLane = 3.35, kStall = 8.2;        // stall lines run from the aisle's edge to here
constexpr double kLineHalf = 0.05;
constexpr double kStallAt[2] = {0.46, 2.92};        // stall lines, off the row of columns
constexpr double kStopAt = 7.5;                     // wheel stops, off the aisle's middle

bool IsHall(const RegionState& r) { return r.home != "service"; }

/** How grime darkens concrete near the floor and under the slab. */
float Grime(double y) {
  constexpr double at[] = {0.0, 0.10, 0.55, 2.4, kHeight}, k[] = {0.60, 0.72, 0.98, 1.0, 0.84};
  for (int i = 0; i + 1 < 5; ++i)
    if (y <= at[i + 1]) return static_cast<float>(k[i] + (k[i + 1] - k[i]) * std::max(0.0, (y - at[i]) / (at[i + 1] - at[i])));
  return static_cast<float>(k[4]);
}

/** Heights at which a face from y0 to y1 is divided, so that Grime shows between them. */
std::vector<double> Rows(double y0, double y1) {
  std::vector<double> out{y0};
  for (double y : {0.10, 0.55, 2.4}) if (y > y0 + 1e-6 && y < y1 - 1e-6) out.push_back(y);
  out.push_back(y1);
  return out;
}

/** An upright face from (x0, z0) to (x1, z1). */
void Face(Writer& w, double x0, double z0, double x1, double z1, double y0, double y1, V3 n) {
  const std::vector<double> ys = Rows(y0, y1);
  for (size_t i = 0; i + 1 < ys.size(); ++i) {
    const float a = Grime(ys[i]), b = Grime(ys[i + 1]);
    w.Shaded({{x0, ys[i], z0}, {x1, ys[i], z1}, {x1, ys[i + 1], z1}, {x0, ys[i + 1], z0}}, n, a, a, b, b);
  }
}

/** The four sides of an upright solid. */
void Sides(Writer& w, const Rect& r, double y0, double y1) {
  Face(w, r.x0, r.z0, r.x1, r.z0, y0, y1, {0, 0, -1});
  Face(w, r.x0, r.z1, r.x1, r.z1, y0, y1, {0, 0, 1});
  Face(w, r.x0, r.z0, r.x0, r.z1, y0, y1, {-1, 0, 0});
  Face(w, r.x1, r.z0, r.x1, r.z1, y0, y1, {1, 0, 0});
}

/** Every pour comes out a little different. */
void Pour(Writer& w, const Rect& r) {
  const float v = static_cast<float>(0.92 + 0.08 * Hash01(r.x0 + r.x1, r.z0 + r.z1, 7u));
  w.r = v; w.g = v; w.bl = v * static_cast<float>(0.985 + 0.015 * Hash01(r.z0, r.x0, 11u));
}

Rect Thick(const Wall& w, double out = 0) { return Grow(RectOf(WallSolid(w, -1)), out); }

// ------------------------------------------------------------------ finishes
struct Tint { float r, g, b; };
/** How one part of the building was finished. */
struct Finish {
  Surface wall;          // poured concrete, or blockwork
  Tint top, low;         // its paint, and that of the band along its foot
  double band;           // the band's height (m), 0 for none
  Tint floor;
  float slab;            // how sooty the slab is
  Tint pipe;
  bool guards;           // black and yellow corners on the columns
  bool columns;          // the band runs round the columns too
};
constexpr Tint kBare{1, 1, 1}, kGalvanised{0.92f, 0.95f, 0.92f};

const Finish& FinishOf(const World& w, int area, const std::string& home) {
  static const Finish parking[] = {
      {Surface::ConcreteWall, {0.94f, 0.93f, 0.90f}, kBare, 0, {0.94f, 0.94f, 0.93f}, 0.92f, kGalvanised, true, false},
      {Surface::BlockWall, {0.86f, 0.87f, 0.80f}, {0.10f, 0.20f, 0.15f}, 1.25, {0.74f, 0.77f, 0.73f}, 0.98f, {0.24f, 0.36f, 0.29f}, false, true},
      {Surface::ConcreteWall, {0.70f, 0.68f, 0.64f}, kBare, 0, {0.34f, 0.34f, 0.35f}, 0.70f, {0.50f, 0.50f, 0.47f}, true, false},
      {Surface::BlockWall, {0.90f, 0.84f, 0.68f}, {0.34f, 0.19f, 0.06f}, 1.05, {0.86f, 0.80f, 0.72f}, 0.90f, kGalvanised, false, true},
      {Surface::BlockWall, {0.72f, 0.77f, 0.80f}, {0.13f, 0.17f, 0.24f}, 1.45, {0.50f, 0.27f, 0.21f}, 0.95f, {0.34f, 0.40f, 0.46f}, true, false},
      {Surface::ConcreteWall, {0.88f, 0.88f, 0.86f}, {0.30f, 0.055f, 0.045f}, 0.80, {0.60f, 0.61f, 0.60f}, 0.80f, {0.60f, 0.58f, 0.52f}, false, true}};
  static const Finish storage[] = {
      {Surface::BlockWall, {0.52f, 0.50f, 0.46f}, kBare, 0, {0.58f, 0.55f, 0.50f}, 0.78f, {0.42f, 0.36f, 0.28f}, true, false},
      {Surface::ConcreteWall, {0.82f, 0.80f, 0.74f}, {0.09f, 0.14f, 0.23f}, 1.20, {0.72f, 0.73f, 0.74f}, 0.92f, kGalvanised, false, true},
      {Surface::BlockWall, {0.80f, 0.77f, 0.66f}, {0.27f, 0.26f, 0.22f}, 1.60, {0.42f, 0.43f, 0.41f}, 0.86f, {0.24f, 0.36f, 0.29f}, true, false}};
  static const Finish service[] = {
      {Surface::BlockWall, {0.88f, 0.85f, 0.68f}, {0.15f, 0.27f, 0.21f}, 1.30, {0.36f, 0.20f, 0.15f}, 0.95f, kGalvanised, false, false},
      {Surface::ConcreteWall, {0.78f, 0.80f, 0.76f}, {0.30f, 0.17f, 0.11f}, 1.10, {0.48f, 0.50f, 0.47f}, 0.88f, {0.42f, 0.36f, 0.28f}, false, false},
      {Surface::BlockWall, {0.66f, 0.70f, 0.70f}, {0.20f, 0.23f, 0.27f}, 1.50, {0.27f, 0.32f, 0.29f}, 0.84f, {0.34f, 0.40f, 0.46f}, false, false}};
  // parts of one kind take turns, so that the same finish does not come twice in a row
  std::vector<int> before;
  for (const RegionState& r : w.regions)
    if (r.home == home && r.area < area && std::find(before.begin(), before.end(), r.area) == before.end()) before.push_back(r.area);
  const size_t n = before.size() + Hash(w.seed, 5, 141) % 60;
  if (home == "storage") return storage[n % 3];
  return home == "service" ? service[n % 3] : parking[n % 6];
}
const Finish& FinishOf(const World& w, int region) { const RegionState& r = w.Region(region); return FinishOf(w, r.area, r.home); }

/** An upright face in a finish: the band along its foot, and the paint above. `v`: how this piece came out. */
void PaintedFace(Piece& p, const Finish& f, double x0, double z0, double x1, double z1, double y0, double y1, V3 n, float v = 1) {
  Writer w = W(p, f.wall);
  const auto part = [&](Tint t, double a, double b) { if (b - a > 1e-6) { w.r = t.r * v; w.g = t.g * v; w.bl = t.b * v; Face(w, x0, z0, x1, z1, a, b, n); } };
  const double cut = std::min(y1, std::max(y0, f.band));
  part(f.low, y0, cut);
  part(f.top, cut, y1);
}
float PourOf(const Rect& r) { return static_cast<float>(0.88 + 0.12 * Hash01(r.x0 + r.x1, r.z0 + r.z1, 7u)); }

// ------------------------------------------------------------------ marks
/** One stain, its middle at `at`, `u` and `v` from there to its right edge and its foot. It lies just off the surface. */
void Mark(Piece& p, int cell, V3 at, V3 u, V3 v, V3 n, double strength) {
  Writer m = W(p, Surface::Stain);
  constexpr double lift = 0.003;
  const V3 o{at.x + n.x * lift, at.y + n.y * lift, at.z + n.z * lift};
  m.r = static_cast<float>(strength); m.g = m.bl = 1;
  m.Quad({o.x - u.x + v.x, o.y - u.y + v.y, o.z - u.z + v.z}, {o.x + u.x + v.x, o.y + u.y + v.y, o.z + u.z + v.z}, {o.x + u.x - v.x, o.y + u.y - v.y, o.z + u.z - v.z}, {o.x - u.x - v.x, o.y - u.y - v.y, o.z - u.z - v.z}, n);
  float* uv = &m.b.uv0[(m.b.Verts() - 4) * 2];
  const double cu = cell % kStainCols, cv = cell / kStainCols;
  const double us[4] = {cu, cu + 1, cu + 1, cu}, vs[4] = {cv + 1, cv + 1, cv, cv};
  for (int i = 0; i < 4; ++i) { uv[i * 2] = static_cast<float>(us[i] / kStainCols); uv[i * 2 + 1] = static_cast<float>(vs[i] / kStainRows); }
}
/** On the floor: `size` by `size * squash`, turned by `turn`. */
void FloorMark(Piece& p, int cell, double x, double z, double size, double squash, double turn, double strength) {
  const double c = std::cos(turn) * size / 2, s = std::sin(turn) * size / 2;
  Mark(p, cell, {x, 0, z}, {c, 0, s}, {-s * squash, 0, c * squash}, {0, 1, 0}, strength);
}
/** What runs down an upright face, from its top: a few places along it, as often as it is long. */
void WallMarks(Piece& p, double x0, double z0, double x1, double z1, double y1, V3 n, uint32_t salt) {
  const double len = std::abs(x1 - x0) + std::abs(z1 - z0);
  const V3 along{(x1 - x0) / len, 0, (z1 - z0) / len};
  const int places = static_cast<int>(len / 2.1);
  for (int k = 0; k < places; ++k) {
    const uint32_t h = Hash(static_cast<uint32_t>(std::lround((x0 + 60) * 16)), static_cast<uint32_t>(std::lround((z0 + 60) * 16)), salt * 64 + static_cast<uint32_t>(k));
    if (h % 100 >= 46) continue;
    const double a = (k + 0.5) * len / places + ((h >> 8) % 100) * 0.008 - 0.4, half = 0.28 + ((h >> 16) % 100) * 0.0042, tall = 0.45 + ((h >> 20) % 64) * 0.013;
    if (a - half < 0.05 || a + half > len - 0.05) continue;
    const int what = (h >> 7) % 10;
    const V3 at{x0 + along.x * a, 0, z0 + along.z * a};
    if (what < 6) Mark(p, what < 4 ? kStainRun : kStainRustRun, {at.x, y1 - tall, at.z}, {along.x * half, 0, along.z * half}, {0, -tall, 0}, n, 0.55 + 0.45 * ((h >> 3) % 8) / 7.0);
    else if (what < 8) Mark(p, kStainCrack + static_cast<int>((h >> 13) % 2), {at.x, 1.5, at.z}, {along.x * half * 1.3, 0, along.z * half * 1.3}, {0, -half * 2.2, 0}, n, 0.8);
    else Mark(p, kStainSoot, {at.x, 0.45, at.z}, {along.x * half * 1.5, 0, along.z * half * 1.5}, {0, -0.44, 0}, n, 0.75);
  }
}

/** A wall on the line between two regions, each side in the finish of the part it faces. */
void WallPiece(Piece& p, const World& w, const Wall& wl, int before, int after, double out) {
  const Rect r = Thick(wl, out);
  Collide(p, Thick(wl), 0, kHeight);
  const Finish &a = FinishOf(w, before < 0 ? after : before), &b = FinishOf(w, after < 0 ? before : after);
  const float v = PourOf(r);
  if (wl.Horizontal()) {
    PaintedFace(p, a, r.x0, r.z0, r.x1, r.z0, 0, kHeight, {0, 0, -1}, v);
    PaintedFace(p, b, r.x0, r.z1, r.x1, r.z1, 0, kHeight, {0, 0, 1}, v);
    PaintedFace(p, b, r.x0, r.z0, r.x0, r.z1, 0, kHeight, {-1, 0, 0}, v);
    PaintedFace(p, b, r.x1, r.z0, r.x1, r.z1, 0, kHeight, {1, 0, 0}, v);
    WallMarks(p, r.x0, r.z0, r.x1, r.z0, kHeight, {0, 0, -1}, 1);
    WallMarks(p, r.x0, r.z1, r.x1, r.z1, kHeight, {0, 0, 1}, 2);
  } else {
    PaintedFace(p, a, r.x0, r.z0, r.x0, r.z1, 0, kHeight, {-1, 0, 0}, v);
    PaintedFace(p, b, r.x1, r.z0, r.x1, r.z1, 0, kHeight, {1, 0, 0}, v);
    PaintedFace(p, b, r.x0, r.z0, r.x1, r.z0, 0, kHeight, {0, 0, -1}, v);
    PaintedFace(p, b, r.x0, r.z1, r.x1, r.z1, 0, kHeight, {0, 0, 1}, v);
    WallMarks(p, r.x0, r.z0, r.x0, r.z1, kHeight, {-1, 0, 0}, 3);
    WallMarks(p, r.x1, r.z0, r.x1, r.z1, kHeight, {1, 0, 0}, 4);
  }
}

void ConcreteSolid(Piece& p, const Rect& r, bool pour = true, const Passage* frame = nullptr) {
  Writer w = W(p, Surface::ConcreteWall);
  if (pour) Pour(w, r);
  w.frame = frame;
  Sides(w, r, 0, kHeight);
  Collide(p, r, 0, kHeight);
}

/** The wall over an opening, and a steel frame around a door. `a`, `b`: the finishes before and after the line. */
void HeadPiece(Piece& p, const Wall& gap, double head, const Finish* a, const Finish* b, double skin = 0, const Passage* frame = nullptr) {
  const Rect r = Thick(gap, skin);
  Writer w = W(p, a ? b->wall : Surface::ConcreteWall);
  w.frame = frame;
  if (!a) Sides(w, r, head, kHeight);
  else {
    const float v = PourOf(r);
    const bool h = gap.Horizontal();
    PaintedFace(p, h ? *a : *b, r.x0, r.z0, r.x1, r.z0, head, kHeight, {0, 0, -1}, v);
    PaintedFace(p, *b, r.x0, r.z1, r.x1, r.z1, head, kHeight, {0, 0, 1}, v);
    PaintedFace(p, h ? *b : *a, r.x0, r.z0, r.x0, r.z1, head, kHeight, {-1, 0, 0}, v);
    PaintedFace(p, *b, r.x1, r.z0, r.x1, r.z1, head, kHeight, {1, 0, 0}, v);
  }
  w.r = w.g = w.bl = 0.8f;
  w.Down(r.x0, r.z0, r.x1, r.z1, head);
  Collide(p, Thick(gap), head, kHeight);
  if (frame || gap.Length() > 2) return;
  Writer m = W(p, Surface::Metal);
  m.r = 0.50f; m.g = 0.54f; m.bl = 0.53f;
  constexpr double in = 0.02, lap = 0.05, out = 0.018;
  auto bar = [&](double s0, double s1, double y0, double y1, bool under) {
    if (gap.Horizontal()) m.BoxFaces(s0, y0, r.z0 - out, s1, y1, r.z1 + out, true, under);
    else m.BoxFaces(r.x0 - out, y0, s0, r.x1 + out, y1, s1, true, under);
  };
  const double from = gap.Horizontal() ? gap.x0 : gap.z0, to = gap.Horizontal() ? gap.x1 : gap.z1;
  bar(from - lap, from + in, 0, head + lap, false);
  bar(to - in, to + lap, 0, head + lap, false);
  bar(from + in, to - in, head - in, head + lap, true);
}

/** Openings in the wall line a region owns on one side, where that line lies between two areas. */
std::vector<Wall> Openings(const World& w, int region, int side) {
  std::vector<Wall> out;
  const RegionState& r = w.Region(region);
  const int other = side == 0 ? w.Neighbour(region, -1, 0) : w.Neighbour(region, 0, -1);
  if (other < 0 || w.Region(other).area == r.area) return out;
  const double line = side == 0 ? r.rect.x0 : r.rect.z0;
  std::vector<std::pair<double, double>> solid;
  for (const Wall& wl : r.content.walls) {
    if (side == 0 && wl.x0 == wl.x1 && std::abs(wl.x0 - line) < kEps) solid.emplace_back(wl.z0, wl.z1);
    if (side == 1 && wl.z0 == wl.z1 && std::abs(wl.z0 - line) < kEps) solid.emplace_back(wl.x0, wl.x1);
  }
  std::sort(solid.begin(), solid.end());
  double at = side == 0 ? r.rect.z0 : r.rect.x0;
  const double end = side == 0 ? r.rect.z1 : r.rect.x1;
  auto gap = [&](double a, double b) { if (b - a > 1e-6) out.push_back(side == 0 ? Wall{line, a, line, b} : Wall{a, line, b, line}); };
  for (const auto& s : solid) { gap(at, s.first); at = std::max(at, s.second); }
  gap(at, end);
  return out;
}
double HeadOf(const Wall& gap) { return gap.Length() < 2 ? kDoorHead : kGateHead; }

/** A round pipe along x or z, centred at (off, y), smooth. */
void Pipe(Writer& w, bool alongX, double off, double y, double radius, double a, double b) {
  const int n = RoundEnough(radius, 8);
  auto at = [&](double s, double t) {
    const double o = std::sin(t), u = std::cos(t);
    return std::pair<V3, V3>(alongX ? V3{s, y + radius * u, off + radius * o} : V3{off + radius * o, y + radius * u, s}, alongX ? V3{0, u, o} : V3{o, u, 0});
  };
  for (int k = 0; k < n; ++k) {
    const double t0 = 2 * kPi * k / n, t1 = 2 * kPi * (k + 1) / n;
    const auto p0 = at(a, t0), p1 = at(b, t0), p2 = at(b, t1), p3 = at(a, t1);
    w.Push(p0.first, p0.second, a, t0 * radius);
    w.Push(p1.first, p1.second, b, t0 * radius);
    w.Push(p2.first, p2.second, b, t1 * radius);
    w.Push(p3.first, p3.second, a, t1 * radius);
    const double tm = (t0 + t1) / 2;
    w.Close(p0.first, p1.first, p2.first, at(a, tm).second);
  }
}

// ------------------------------------------------------------------ floor and slab
/** Darker along the foot of anything that stands on the floor: there is no ambient occlusion in the game. */
float Contact(double gap) { const double t = std::max(0.0, 1 - gap / 0.55); return static_cast<float>(1 - 0.45 * t * t); }

/** Wheel tracks: darker where the tyres go, on both sides of an aisle's middle. */
float Track(double off) {
  constexpr double at[] = {0.5, 0.95, 1.4}, k[] = {0.95, 0.74, 1.0};
  const double x = std::abs(off);
  if (x <= at[0]) return 0.95f;
  for (int i = 0; i < 2; ++i) if (x <= at[i + 1]) return static_cast<float>(k[i] + (k[i + 1] - k[i]) * (x - at[i]) / (at[i + 1] - at[i]));
  return 1.f;
}

/** Cut lines in ascending order, none closer together than 2 cm. */
std::vector<double> Cuts(std::vector<double> at, double lo, double hi) {
  std::sort(at.begin(), at.end());
  std::vector<double> out{lo};
  for (double v : at) if (v > out.back() + 0.02 && v < hi - 0.02) out.push_back(v);
  out.push_back(hi);
  return out;
}

/**
 * The floor of a region, minus what fills it (`solid`): a grid fine enough around the feet of walls,
 * columns and closed rooms to shade them in, with the stall lines of a hall set flush into it.
 * Only what the region itself owns is shaded, so a neighbour's change never leaves this mesh behind.
 */
void FloorPiece(Piece& p, const World& w, int region, const std::vector<Rect>& solid, float damp) {
  const RegionState& reg = w.Region(region);
  const Rect& R = reg.rect;
  const bool hall = IsHall(reg);
  const double c = R.Cx(), row = R.Cz();
  std::vector<Rect> stand = solid, lines;
  for (const Wall& wl : reg.content.walls) stand.push_back(Thick(wl));
  for (const Pillar& pl : reg.content.pillars) stand.push_back(RectOf(PillarSolid(pl, -1)));
  for (const Solid& s : w.ShellSolids()) if (Overlaps(RectOf(s), R)) stand.push_back(RectOf(s));
  std::vector<double> xs, zs;
  for (const Rect& r : stand)
    for (double d : {0.0, 0.12, 0.30, 0.55}) {
      xs.push_back(r.x0 - d); xs.push_back(r.x1 + d);
      zs.push_back(r.z0 - d); zs.push_back(r.z1 + d);
    }
  if (hall) {
    for (double d : {0.5, 0.95, 1.4}) { xs.push_back(c - d); xs.push_back(c + d); }
    for (int s = -1; s <= 1; s += 2) {
      int n = 0;
      for (double off : {-kStallAt[1], -kStallAt[0], kStallAt[0], kStallAt[1]}) {
        if (Hash(w.seed, static_cast<uint32_t>(region * 8 + n++ + (s > 0 ? 4 : 0)), 91) % 8 == 0) continue; // worn away altogether
        lines.push_back({s < 0 ? c - kStall : c + kLane, row + off - kLineHalf, s < 0 ? c - kLane : c + kStall, row + off + kLineHalf});
      }
    }
  }
  // the ends of the lines go first: a cut 2 cm away from one of them must give way to it
  std::vector<double> keepX, keepZ;
  for (const Rect& l : lines) { keepX.push_back(l.x0); keepX.push_back(l.x1); keepZ.push_back(l.z0); keepZ.push_back(l.z1); }
  for (const Rect& r : solid) { keepX.push_back(r.x0); keepX.push_back(r.x1); keepZ.push_back(r.z0); keepZ.push_back(r.z1); }
  auto merge = [](std::vector<double>& all, const std::vector<double>& keep) {
    std::vector<double> out;
    for (double v : all) { bool close = false; for (double k : keep) close = close || std::abs(v - k) < 0.021; if (!close) out.push_back(v); }
    out.insert(out.end(), keep.begin(), keep.end());
    all = out;
  };
  merge(xs, keepX);
  merge(zs, keepZ);
  xs = Cuts(xs, R.x0, R.x1);
  zs = Cuts(zs, R.z0, R.z1);
  std::vector<float> shade(xs.size() * zs.size());
  for (size_t j = 0; j < zs.size(); ++j)
    for (size_t i = 0; i < xs.size(); ++i) {
      double gap = 1e9;
      for (const Rect& r : stand) gap = std::min(gap, PointGap(r, xs[i], zs[j]));
      shade[j * xs.size() + i] = Contact(gap) * (hall ? Track(xs[i] - c) : 1.f);
    }
  Writer f = W(p, Surface::ConcreteFloor), line = W(p, Surface::RoadPaint);
  f.a = line.a = damp;
  // every bay was poured on its own day; what the floor was coated with lies under the stall lines as well
  const Finish& fin = FinishOf(w, region);
  const float pour = static_cast<float>(0.84 + 0.16 * Hash01(R.x0, R.z0, 12u)), cool = static_cast<float>(0.97 + 0.03 * Hash01(R.z0, R.x0, 13u));
  f.r = fin.floor.r * pour; f.g = fin.floor.g * pour; f.bl = fin.floor.b * pour * cool;
  line.r = 0.55f + 0.45f * f.r; line.g = 0.55f + 0.45f * f.g; line.bl = 0.55f + 0.45f * f.bl;
  auto inside = [](const std::vector<Rect>& rs, double x, double z) { for (const Rect& r : rs) if (r.Contains(x, z)) return true; return false; };
  for (size_t j = 0; j + 1 < zs.size(); ++j)
    for (size_t i = 0; i + 1 < xs.size(); ++i) {
      const double mx = (xs[i] + xs[i + 1]) / 2, mz = (zs[j] + zs[j + 1]) / 2;
      if (inside(solid, mx, mz)) continue;
      const float *a = &shade[j * xs.size() + i], *b = a + xs.size();
      (inside(lines, mx, mz) ? line : f).Shaded({{xs[i], 0, zs[j]}, {xs[i + 1], 0, zs[j]}, {xs[i + 1], 0, zs[j + 1]}, {xs[i], 0, zs[j + 1]}}, {0, 1, 0}, a[0], a[1], b[1], b[0]);
    }
}

/** Joints between two pours, and what has been dripped, driven and dragged over them since. */
void FloorMarks(Piece& p, const World& w, const RegionState& reg) {
  const Rect& R = reg.rect;
  const double c = R.Cx(), row = R.Cz();
  Rng r(Hash(w.seed, static_cast<uint32_t>(reg.index), 142));
  if (!IsHall(reg)) { // the corridors: scuffs and cracks between their walls
    if (!reg.content.passages.empty()) return;
    for (double z : {R.z0 + 1.6, row + 0.4, R.z1 - 1.5}) { const double k = r(), turn = r.Range(-0.4, 0.4) + 1.57, at = r.Range(-0.25, 0.25), size = r.Range(0.9, 1.4); if (k < 0.75) FloorMark(p, k < 0.25 ? kStainCrack : k < 0.55 ? kStainScuff : kStainRing, c + at, z, size, 0.8, turn, 0.85); }
    return;
  }
  Writer j = W(p, Surface::CarTrim);
  j.r = j.g = j.bl = 0.035f;
  const auto same = [&](int n) { return n >= 0 && w.Region(n).area == reg.area; };
  if (same(w.Neighbour(reg.index, 0, -1))) j.Up(R.x0 + 0.1, R.z0 - 0.007, R.x1 - 0.1, R.z0 + 0.007, 0.0015);
  if (same(w.Neighbour(reg.index, -1, 0))) j.Up(R.x0 - 0.007, R.z0 + 0.1, R.x0 + 0.007, R.z1 - 0.1, 0.0015);
  const bool cars = reg.home == "parking";
  for (int s = -1; s <= 1; s += 2)
    for (double dz : {-kStallMid, kStallMid}) { // under the engines
      const double k = r(), size = r.Range(0.5, 1.35), x = r.Range(4.6, 7.2), z = r.Range(-0.3, 0.3), turn = r.Range(0, 6.28), deep = r.Range(0.6, 1.0);
      const int cell = kStainOil + r.Int(3);
      if (k < (cars ? 0.62 : 0.2)) FloorMark(p, cell, c + s * x, row + dz + z, size, 0.9, turn, deep);
    }
  for (int k = 0; k < 2; ++k) { // tyres that braked or turned; pallet trucks in the stores
    const double take = r(), z = r.Range(R.z0 + 2.2, R.z1 - 2.2), x = r.Range(-0.7, 0.7), turn = 1.571 + r.Range(-0.16, 0.16), size = r.Range(2.6, 4.2);
    if (take < 0.45) FloorMark(p, kStainTyres, c + x, z, size, 0.42, turn, 0.8);
  }
  const double crack = r(), cx = r.Range(-4.5, 4.5), cz = r.Range(-2.0, 2.0), long_ = r.Range(2.4, 4.0), ct = r.Range(0, 6.28);
  if (crack < 0.55) FloorMark(p, kStainCrack + (crack < 0.27 ? 0 : 1), c + cx * 0.8, row + cz, long_, 1, ct, 0.9);
  const double patch = r(), px = r.Range(-2.4, 2.4), pz = r.Range(-3.0, 3.0), pt = r.Range(-0.06, 0.06), ps = r.Range(0.9, 1.9);
  if (patch < 0.22) FloorMark(p, kStainPatch, c + px, row + pz, ps, 0.7, pt, 0.9); // cut open and filled again
  const double ring = r(), qx = r.Range(-6.0, 6.0), qz = r.Range(-2.6, 2.6), qs = r.Range(1.0, 2.4);
  if (ring < 0.5) FloorMark(p, kStainRing, c + qx, row + qz, qs, 0.85, ring * 12, 0.8);
  if (Hash(w.seed, static_cast<uint32_t>(reg.index), 143) % 3 == 0) { // a drain beside the aisle, with a rusty grating
    const double x = c + 2.95, z = row - 2.7, half = 0.16;
    FloorMark(p, kStainRust, x, z, 0.95, 1, 0, 0.9);
    j.r = j.g = j.bl = 0.012f;
    j.Up(x - half, z - half, x + half, z + half, 0.004);
    Writer m = W(p, Surface::Metal);
    m.r = 0.32f; m.g = 0.25f; m.bl = 0.19f;
    for (int k = 0; k < 6; ++k) m.Up(x - half, z - half + 0.012 + k * 0.054, x + half, z - half + 0.038 + k * 0.054, 0.006);
    m.Up(x - half, z - half, x - half + 0.02, z + half, 0.0065);
    m.Up(x + half - 0.02, z - half, x + half, z + half, 0.0065);
  }
  if (!cars || (reg.j + reg.area) % 2) return;
  // which way to drive, painted on the aisle long ago
  Writer a = W(p, Surface::RoadPaint);
  a.a = 0;
  const float tone = 0.82f;
  a.r = a.g = a.bl = tone;
  const double way = Hash(w.seed, static_cast<uint32_t>(reg.area), 144) % 2 ? 1 : -1, z0 = row + 1.7 * -way, z1 = row + 0.5 * way, tip = row + 1.7 * way;
  a.Up(c - 0.09, std::min(z0, z1), c + 0.09, std::max(z0, z1), 0.002);
  a.Quad({c - 0.32, 0.002, z1}, {c + 0.32, 0.002, z1}, {c, 0.002, tip}, {c, 0.002, tip}, {0, 1, 0});
  a.b.idx.resize(a.b.idx.size() - 3); // it is a triangle
}

/** Beams: across the building on every row of columns, and along it over the columns. `solid`: where
 *  closed rooms and passages stand, which the beams run into. */
void Beams(Piece& p, const Rect& R, const std::vector<Rect>& solid, float tone) {
  Writer w = W(p, Surface::ConcreteCeiling);
  w.a = 0; // no damp on the beams
  const double c = R.Cx(), row = R.Cz();
  for (const Rect& b : FloorPieces({R.x0, row - kBeamHalf, R.x1, row + kBeamHalf}, solid)) {
    w.r = w.g = w.bl = 0.96f * tone;
    Face(w, b.x0, b.z0, b.x1, b.z0, kBeam, kHeight, {0, 0, -1});
    Face(w, b.x0, b.z1, b.x1, b.z1, kBeam, kHeight, {0, 0, 1});
    w.Down(b.x0, b.z0, b.x1, b.z1, kBeam);
  }
  std::vector<Rect> cut = solid;
  cut.push_back({R.x0, row - kBeamHalf, R.x1, row + kBeamHalf}); // hidden inside the beam across
  for (int s = -1; s <= 1; s += 2)
    for (const Rect& b : FloorPieces({c + s * kColumnOff - kRibHalf, R.z0, c + s * kColumnOff + kRibHalf, R.z1}, cut)) {
      w.r = w.g = w.bl = 0.96f * tone;
      Face(w, b.x0, b.z0, b.x0, b.z1, kRib, kHeight, {-1, 0, 0});
      Face(w, b.x1, b.z0, b.x1, b.z1, kRib, kHeight, {1, 0, 0});
      w.Down(b.x0, b.z0, b.x1, b.z1, kRib);
    }
}

// ------------------------------------------------------------------ columns
/** "C11" as cells of the ColumnMark sheet: the column's line along the building (A-L) and its row. */
std::vector<int> Digits(int number) {
  std::vector<int> out;
  if (number > 9) out.push_back(kMarkDigits + number / 10);
  out.push_back(kMarkDigits + number % 10);
  return out;
}

/** The paint of a column's band: by blocks of four columns by four rows, whatever the number says. */
void BandPaint(Writer& m, const RegionState& reg) {
  static const float band[4][3] = {{0.15f, 0.26f, 0.32f}, {0.42f, 0.32f, 0.12f}, {0.36f, 0.15f, 0.12f}, {0.19f, 0.28f, 0.19f}};
  const float* k = band[(reg.i / 2 + reg.j / 4 * 2) % 4];
  m.r = k[0]; m.g = k[1]; m.bl = k[2];
}

/** One cell of the ColumnMark sheet on an upright face, from a to b along it; v0..v1 of the cell's height, from its top. */
void MarkQuad(Writer& m, int cell, V3 a, V3 b, double y0, double y1, V3 n, double v0 = 0, double v1 = 1) {
  m.Quad({a.x, y0, a.z}, {b.x, y0, b.z}, {b.x, y1, b.z}, {a.x, y1, a.z}, n);
  // UV0 is the character's cell; UV1 stays in metres, for the flaking
  float* uv = &m.b.uv0[(m.b.Verts() - 4) * 2];
  const double cu = cell % kMarkCols, cv = cell / kMarkCols;
  const double us[4] = {cu, cu + 1, cu + 1, cu}, vs[4] = {cv + v1, cv + v1, cv + v0, cv + v0};
  for (int i = 0; i < 4; ++i) { uv[i * 2] = static_cast<float>(us[i] / kMarkCols); uv[i * 2 + 1] = static_cast<float>(vs[i] / kMarkRows); }
}

/** What has been fixed to a column, or run down it, over the years. Its number stays clear. */
void ColumnFittings(Piece& p, const World& w, const RegionState& reg, const Rect& r, const Finish& fin) {
  const bool east = r.Cx() > reg.rect.Cx();
  const uint32_t h = Hash(w.seed, static_cast<uint32_t>(reg.index * 2 + (east ? 1 : 0)), 145);
  if (fin.guards) { // rubber corners, black and yellow
    Writer g = W(p, Surface::CarTrim);
    constexpr double wide = 0.055, thick = 0.007, tall = 0.15;
    for (int k = 0; k < 6; ++k) {
      if (k % 2) { g.r = 0.34f; g.g = 0.23f; g.bl = 0.03f; } else g.r = g.g = g.bl = 0.018f;
      for (double x : {r.x0, r.x1}) for (double z : {r.z0, r.z1}) {
        const double sx = x < r.Cx() ? 1 : -1, sz = z < r.Cz() ? 1 : -1, x0 = x - sx * thick, z0 = z - sz * thick, y0 = 0.12 + k * tall, y1 = y0 + tall;
        g.Quad({x0, y0, z0}, {x0, y0, z + sz * wide}, {x0, y1, z + sz * wide}, {x0, y1, z0}, {-sx, 0, 0});
        g.Quad({x0, y0, z0}, {x + sx * wide, y0, z0}, {x + sx * wide, y1, z0}, {x0, y1, z0}, {0, 0, -sz});
      }
    }
  }
  const double face = h & 1 ? 1 : -1, z = face > 0 ? r.z1 : r.z0; // one of the sides across the aisle
  const V3 n{0, 0, face};
  const uint32_t what = (h >> 4) % 100;
  if ((h >> 12) % 100 < 38) Mark(p, (h >> 9) % 3 ? kStainRun : kStainRustRun, {r.Cx() + (((h >> 20) % 100) - 50.0) * 0.003, 2.24, z}, {0.24, 0, 0}, {0, -0.46, 0}, n, 0.9);
  if (what < 13) { // a switch box and the pipe its cables come down in, beside the number
    Writer m = W(p, Surface::Metal);
    const double x = r.Cx() - 0.05, y0 = 0.62, y1 = 1.06, z0 = std::min(z, z + face * 0.09), z1 = std::max(z, z + face * 0.09), px = r.Cx() + 0.355;
    m.r = 0.36f; m.g = 0.40f; m.bl = 0.38f;
    m.BoxFaces(x - 0.17, y0, z0, x + 0.17, y1, z1, true, true);
    m.r = 0.62f; m.g = 0.62f; m.bl = 0.58f;
    m.BoxFaces(x + 0.10, (y0 + y1) / 2 - 0.03, std::min(z + face * 0.09, z + face * 0.105), x + 0.13, (y0 + y1) / 2 + 0.03, std::max(z + face * 0.09, z + face * 0.105), true, true);
    m.BoxFaces(px - 0.012, 0.80, std::min(z, z + face * 0.024), px + 0.012, kBeam, std::max(z, z + face * 0.024), false, true);
    m.BoxFaces(x + 0.17, 0.80, std::min(z, z + face * 0.024), px + 0.012, 0.824, std::max(z, z + face * 0.024), true, true);
  } else if (what < 22) { // a fire extinguisher on its bracket
    Writer m = W(p, Surface::CarPaint);
    const double x = r.Cx() + (h & 2 ? 0.14 : -0.14), zc = z + face * 0.085, radius = 0.072;
    const int sides = RoundEnough(radius, 10);
    const double up[4][2] = {{radius, 0.52}, {radius, 0.94}, {0.03, 1.0}, {0.022, 1.045}};
    for (int q = 0; q + 1 < 4; ++q)
      for (int i = 0; i < sides; ++i) {
        const double t0 = 2 * kPi * i / sides, t1 = 2 * kPi * (i + 1) / sides, tm = (t0 + t1) / 2;
        m.r = q < 2 ? 0.30f : 0.05f; m.g = q < 2 ? 0.022f : 0.05f; m.bl = q < 2 ? 0.018f : 0.05f;
        const auto at = [&](int k, double t) { return V3{x + up[k][0] * std::cos(t), up[k][1], zc + up[k][0] * std::sin(t)}; };
        const V3 out = Norm({std::cos(tm), q == 1 ? 0.8 : 0.0, std::sin(tm)});
        m.Quad(at(q, t0), at(q, t1), at(q + 1, t1), at(q + 1, t0), out);
      }
    Writer k = W(p, Surface::Metal);
    k.r = k.g = k.bl = 0.3f;
    k.BoxFaces(x - 0.08, 0.80, std::min(z, z + face * 0.16), x + 0.08, 0.825, std::max(z, z + face * 0.16), true, true);
  }
}

void ColumnPiece(Piece& p, const World& w, const RegionState& reg, const Pillar& pl) {
  const Rect r = RectOf(PillarSolid(pl, -1));
  const Finish& fin = FinishOf(w, reg.index);
  Writer c = W(p, Surface::ConcreteWall);
  Pour(c, r);
  const double foot = fin.columns ? std::min(fin.band, kBandLow) : 0;
  if (foot < kBandLow - 1e-6) Sides(c, r, foot, kBandLow);
  Sides(c, r, kBandHigh, kHeight);
  if (foot > 0) { c.r = fin.low.r; c.g = fin.low.g; c.bl = fin.low.b; Sides(c, r, 0, foot); }
  Collide(p, r, 0, kHeight);
  ColumnFittings(p, w, reg, r, fin);
  Writer m = W(p, Surface::ColumnMark);
  BandPaint(m, reg);
  const ColumnNo no = ColumnNumber(w, reg.index, pl.x > reg.rect.Cx() ? 1 : -1);
  std::vector<int> label = Digits(no.number);
  label.insert(label.begin(), no.letter);
  const double margin = (r.W() - kCharW * static_cast<double>(label.size())) / 2;
  // each side: blank paint, the characters, blank paint, from left to right as one reads it
  const V3 normals[4] = {{0, 0, 1}, {0, 0, -1}, {1, 0, 0}, {-1, 0, 0}};
  for (const V3& n : normals) {
    const V3 right{n.z, 0, -n.x};
    const V3 mid{r.Cx() + n.x * r.W() / 2, 0, r.Cz() + n.z * r.D() / 2};
    double at = -r.W() / 2;
    for (int q = -1; q <= static_cast<int>(label.size()); ++q) {
      const bool edge = q < 0 || q == static_cast<int>(label.size());
      const int cell = edge ? kMarkBlank : label[static_cast<size_t>(q)];
      const double wide = edge ? margin : kCharW;
      MarkQuad(m, cell, {mid.x + right.x * at, 0, mid.z + right.z * at}, {mid.x + right.x * (at + wide), 0, mid.z + right.z * (at + wide)}, kBandLow, kBandHigh, n);
      at += wide;
    }
  }
}

// ------------------------------------------------------------------ what stands on the floor
/** Wheel stops at the back of the stalls; none where an opening is or could be. */
void WheelStops(Piece& p, const World& w, int region) {
  const RegionState& reg = w.Region(region);
  const Rect& R = reg.rect;
  Writer m = W(p, Surface::ConcreteWall);
  const int below = w.Neighbour(region, 0, 1);
  for (int s = -1; s <= 1; s += 2) {
    const int beside = w.Neighbour(region, s, 0);
    const bool wall = beside >= 0 && w.Region(beside).area != reg.area;
    bool gate = false;
    if (wall) for (const auto& g : BayOpenings(w, s < 0 ? region : beside, 0)) gate = gate || g.second > R.z1 - 1.0;
    for (int k = 0; k < 3; ++k) {
      if (k == 1 && wall) continue; // a door may open here
      if (k == 2 && (gate || below < 0 || w.Region(below).area != reg.area)) continue;
      const uint32_t h = Hash(w.seed, static_cast<uint32_t>(region * 6 + k + (s > 0 ? 3 : 0)), 93);
      if (h % 8 == 0) continue; // gone
      const double x = R.Cx() + s * kStopAt, z = (k == 2 ? R.z1 : R.Cz() + (k == 0 ? -1 : 1) * 1.69) + ((h >> 8) % 100) * 0.001 - 0.05;
      const float v = 0.75f + 0.25f * static_cast<float>((h >> 16) % 100) / 100.f;
      m.r = v; m.g = v * 0.80f; m.bl = v * 0.30f; // yellow paint, mostly dust by now
      m.BoxFaces(x - 0.075, 0, z - 0.85, x + 0.075, 0.10, z + 0.85, true, false);
    }
  }
}

void CratePiece(Piece& p, const Crate& k) {
  const Rect& r = k.r;
  Collide(p, r, 0, k.h);
  Writer w = W(p, Surface::Timber);
  constexpr double deck = 0.12;
  // a pallet: boards on three runners
  w.r = 0.72f; w.g = 0.70f; w.bl = 0.68f;
  for (int i = 0; i < 3; ++i) {
    const double z = r.z0 + 0.05 + (r.D() - 0.1) * i / 2;
    w.BoxFaces(r.x0, 0, z - 0.05, r.x1, deck - 0.025, z + 0.05, false, false);
  }
  w.BoxFaces(r.x0 - 0.02, deck - 0.025, r.z0 - 0.02, r.x1 + 0.02, deck, r.z1 + 0.02, true, true);
  // the crates on it, no two of quite the same age or place
  const int n = std::max(1, static_cast<int>(std::lround((k.h - 0.55) / 0.6)) + 1);
  const double unit = (k.h - deck) / n;
  for (int i = 0; i < n; ++i) {
    const double h = Hash01(r.x0 + i, r.z0, 21u), jx = 0.03 * (Hash01(r.z0, r.x0 + i, 22u) - 0.5), jz = 0.03 * (Hash01(r.z1 + i, r.x0, 23u) - 0.5);
    const float v = static_cast<float>(0.70 + 0.30 * h);
    w.r = v; w.g = v * static_cast<float>(0.96 + 0.04 * Hash01(r.x1, r.z0 + i, 24u)); w.bl = w.g;
    const double x0 = r.x0 + 0.035 + jx, x1 = r.x1 - 0.035 + jx, z0 = r.z0 + 0.035 + jz, z1 = r.z1 - 0.035 + jz, y0 = deck + unit * i, y1 = y0 + unit - 0.012;
    const size_t first = w.b.Verts();
    w.BoxFaces(x0, y0, z0, x1, y1, z1, true, false);
    // battens up the corners and round the top
    constexpr double b = 0.07, t = 0.014;
    w.r *= 0.9f; w.g *= 0.9f; w.bl *= 0.9f;
    for (double x : {x0, x1 - b}) for (double z : {z0, z1 - b}) w.BoxFaces(x - (x == x0 ? t : 0), y0, z - (z == z0 ? t : 0), x + b + (x == x0 ? 0 : t), y1 + 0.002, z + b + (z == z0 ? 0 : t), true, false);
    // boards are cut to the crate, not to the building: start the texture at its corner
    for (size_t q = first; q < w.b.Verts(); ++q) {
      const float *N = &w.b.nrm[q * 3], *P = &w.b.pos[q * 3];
      const bool flat = std::abs(N[1]) > 0.5f, facesX = std::abs(N[0]) > 0.5f;
      const double u = flat || !facesX ? P[0] - x0 : P[2] - z0, vv = flat ? P[2] - z0 : y1 - P[1];
      w.b.uv0[q * 2] = static_cast<float>((u + 3 * h) / w.repeat);
      w.b.uv0[q * 2 + 1] = static_cast<float>(vv / w.repeat);
    }
  }
}

/** Boxes on a door, placed as one faces it: along it from its middle, up, and out of the wall. (x, z): its foot; n: out of the wall. */
struct DoorBox {
  Writer m;
  double x, z;
  V3 n;
  void Paint(float r, float g, float b) { m.r = r; m.g = g; m.bl = b; }
  V3 At(double a, double d) const { return {x + n.z * a + n.x * d, 0, z - n.x * a + n.z * d}; }
  void Box(double a, double b, double y0, double y1, double d0, double d1, bool under) {
    const V3 p = At(a, d0), q = At(b, d1);
    m.BoxFaces(std::min(p.x, q.x), y0, std::min(p.z, q.z), std::max(p.x, q.x), y1, std::max(p.z, q.z), true, under);
  }
};

void DoorFrame(DoorBox& d) {
  d.Paint(0.50f, 0.54f, 0.53f);
  d.Box(-0.57, -0.50, 0, 2.17, -0.01, 0.03, false);
  d.Box(0.50, 0.57, 0, 2.17, -0.01, 0.03, false);
  d.Box(-0.50, 0.50, 2.10, 2.17, -0.01, 0.03, true);
}

/** A steel door that does not open, on a face of a closed room. (x, z): its middle; n: out of the wall. */
void FakeDoor(Piece& p, double x, double z, V3 n) {
  DoorBox d{W(p, Surface::Metal), x, z, n};
  DoorFrame(d);
  const float v = static_cast<float>(0.9 + 0.2 * Hash01(x, z, 31u));
  d.Paint(0.44f * v, 0.53f * v, 0.53f * v);
  d.Box(-0.50, 0.50, 0, 2.10, -0.01, 0.012, false);
  d.Paint(0.85f, 0.85f, 0.85f);
  d.Box(0.36, 0.43, 0.96, 1.14, 0.0, 0.022, true); // lock plate
  d.Box(0.31, 0.43, 1.05, 1.075, 0.022, 0.06, true); // lever
}

/** The closed room behind the way out once it stands open: a dark hole in the corridor's wall. */
void OpenRoom(Piece& p, const Rect& b, const ExitDoor& e, const Finish& fin) {
  using namespace exitdoor;
  const double face = e.x, back = e.x - e.nx * kDepth, z0 = e.z - kLeafHalf, z1 = e.z + kLeafHalf;
  const Rect hole{std::min(face, back), z0, std::max(face, back), z1};
  for (const Rect& r : FloorPieces(b, {hole})) Collide(p, r, 0, kHeight);
  Collide(p, hole, kLeafTop, kHeight);
  const float v = PourOf(b);
  PaintedFace(p, fin, b.x0, b.z0, b.x1, b.z0, 0, kHeight, {0, 0, -1}, v);
  PaintedFace(p, fin, b.x0, b.z1, b.x1, b.z1, 0, kHeight, {0, 0, 1}, v);
  const double other = e.nx > 0 ? b.x0 : b.x1;
  PaintedFace(p, fin, other, b.z0, other, b.z1, 0, kHeight, {-e.nx, 0, 0}, v);
  PaintedFace(p, fin, face, b.z0, face, z0, 0, kHeight, {e.nx, 0, 0}, v);
  PaintedFace(p, fin, face, z1, face, b.z1, 0, kHeight, {e.nx, 0, 0}, v);
  PaintedFace(p, fin, face, z0, face, z1, kLeafTop, kHeight, {e.nx, 0, 0}, v);
  Writer k = W(p, Surface::HoleDark);
  k.Quad({face, 0, z0}, {back, 0, z0}, {back, kLeafTop, z0}, {face, kLeafTop, z0}, {0, 0, 1});
  k.Quad({face, 0, z1}, {back, 0, z1}, {back, kLeafTop, z1}, {face, kLeafTop, z1}, {0, 0, -1});
  k.Quad({back, 0, z0}, {back, 0, z1}, {back, kLeafTop, z1}, {back, kLeafTop, z0}, {e.nx, 0, 0});
  k.Up(hole.x0, z0, hole.x1, z1, 0);
  k.Down(hole.x0, z0, hole.x1, z1, kLeafTop);
}

/** A closed room, painted as the corridor is. */
void ClosedRoom(Piece& p, const Rect& r, const Finish& f) {
  const float v = PourOf(r);
  PaintedFace(p, f, r.x0, r.z0, r.x1, r.z0, 0, kHeight, {0, 0, -1}, v);
  PaintedFace(p, f, r.x0, r.z1, r.x1, r.z1, 0, kHeight, {0, 0, 1}, v);
  PaintedFace(p, f, r.x0, r.z0, r.x0, r.z1, 0, kHeight, {-1, 0, 0}, v);
  PaintedFace(p, f, r.x1, r.z0, r.x1, r.z1, 0, kHeight, {1, 0, 0}, v);
  Collide(p, r, 0, kHeight);
}

/** Closed rooms along the service corridors: solid from floor to slab, some with a door. */
void ClosedRooms(Piece& p, const World& w, const RegionState& reg) {
  const double c = reg.rect.Cx();
  const bool leadsOut = reg.index == w.exit.region;
  const ExitDoor e = ExitDoorOf(w);
  const Finish& fin = FinishOf(w, reg.index);
  for (const Rect& b : reg.content.blocks) {
    const bool way = leadsOut && Grow(b, 0.01).Contains(e.x - e.nx * 0.1, e.z);
    if (way && w.exit.open) OpenRoom(p, b, e, fin);
    else ClosedRoom(p, b, fin);
    if (std::abs(std::abs(b.Cx() - c) - (kCorridor + b.W()) / 2) > 0.01) continue; // behind a passage
    const uint32_t h = Hash(w.seed, static_cast<uint32_t>(std::lround((b.x0 + 60) * 8) * 4096 + std::lround((b.z0 + 60) * 8)), 94);
    const double s = b.Cx() < c ? 1 : -1; // towards the corridor
    if (way) { // its leaf hangs apart: BuildExitLeaf
      DoorBox d{W(p, Surface::Metal), e.x, e.z, {e.nx, 0, 0}};
      DoorFrame(d);
    } else if (b.D() > 3 && h % 10 < 7) FakeDoor(p, s > 0 ? b.x1 : b.x0, b.Cz() + ((h >> 8) % 100) * 0.018 - 0.9, {s, 0, 0});
    const bool north = b.z0 < reg.rect.z0 + 0.01; // its south face is on the cross corridor
    if ((h >> 4) % 10 < 5) FakeDoor(p, b.Cx() + (static_cast<double>((h >> 16) % 100) - 50) * 0.04, north ? b.z1 : b.z0, {0, 0, north ? 1.0 : -1.0});
  }
}

// ------------------------------------------------------------------ under the slab
void Pipes(Piece& p, const World& w, const RegionState& reg, const std::vector<Rect>& solid) {
  const Rect& R = reg.rect;
  const double c = R.Cx();
  Writer m = W(p, Surface::Metal);
  auto run = [&](double off, double y, double radius) {
    for (const Rect& q : FloorPieces({off - radius, R.z0, off + radius, R.z1}, solid)) Pipe(m, false, off, y, radius, q.z0, q.z1);
  };
  const Tint t = FinishOf(w, reg.index).pipe;
  auto grey = [&] { m.r = t.r; m.g = t.g; m.bl = t.b; };
  auto red = [&] { m.r = 0.78f; m.g = 0.15f; m.bl = 0.11f; };
  if (!IsHall(reg)) {
    grey(); run(c - 0.74, 2.98, 0.055);
    red(); run(c - 0.58, 3.02, 0.03);
    return;
  }
  grey(); run(c + 2.4, 2.58, 0.08);
  for (double dz : {-2.1, 2.1}) { // hangers
    m.BoxFaces(c + 2.392, 2.655, R.Cz() + dz - 0.012, c + 2.408, kHeight, R.Cz() + dz + 0.012, false, false);
    m.BoxFaces(c + 2.30, 2.485, R.Cz() + dz - 0.015, c + 2.73, 2.497, R.Cz() + dz + 0.015, true, true);
  }
  red(); run(c + 2.685, 2.56, 0.045);
  if (Hash(w.seed, static_cast<uint32_t>(reg.area * 8 + reg.i), 95) % 10 < 6) { // an air duct down the other side
    grey();
    m.BoxFaces(c - 2.80, 2.42, R.z0, c - 2.44, 2.69, R.z1, true, true);
  }
}

/** One bare tube in a steel batten, on rods from the slab. */
void TubePiece(Piece& p, const Fixture& f, int index, double y, std::vector<LensRef>& lenses) {
  Writer m = W(p, Surface::Metal);
  auto box = [&](double a, double b, double half, double y0, double y1, bool under) {
    if (f.alongX) m.BoxFaces(f.x + a, y0, f.z - half, f.x + b, y1, f.z + half, false, under);
    else m.BoxFaces(f.x - half, y0, f.z + a, f.x + half, y1, f.z + b, false, under);
  };
  m.r = m.g = 1; m.bl = 0.97f;
  box(-0.62, 0.62, 0.045, y + 0.055, y + 0.105, true);
  box(-0.61, -0.585, 0.022, y, y + 0.055, true);
  box(0.585, 0.61, 0.022, y, y + 0.055, true);
  m.r = m.g = m.bl = 0.6f;
  for (double a : {-0.45, 0.45}) box(a - 0.006, a + 0.006, 0.006, y + 0.105, kHeight, false);
  Writer lens = W(p, Surface::TubeLens);
  LensRef ref;
  ref.fixture = index;
  ref.first = static_cast<uint32_t>(lens.b.Verts());
  Pipe(lens, f.alongX, f.alongX ? f.z : f.x, y + 0.026, 0.019, (f.alongX ? f.x : f.z) - 0.585, (f.alongX ? f.x : f.z) + 0.585);
  ref.count = static_cast<uint32_t>(lens.b.Verts()) - ref.first;
  lenses.push_back(ref);
}

/** The wall pieces and openings a region owns on one side. */
void LinePiece(Piece& p, const World& w, int region, int side) {
  const std::vector<Wall> gaps = Openings(w, region, side);
  if (gaps.empty()) return;
  const Finish &a = FinishOf(w, side == 0 ? w.Neighbour(region, -1, 0) : w.Neighbour(region, 0, -1)), &b = FinishOf(w, region);
  for (const Wall& g : gaps) HeadPiece(p, g, HeadOf(g), &a, &b, OwnSkin(w.Region(region)));
}

} // namespace

ExitLeaf BuildExitLeaf(const World& w) {
  using namespace exitdoor;
  ExitLeaf out;
  if (!HasExit(w)) return out;
  const ExitDoor e = ExitDoorOf(w);
  // its lever is on the keypad's side, north; it hangs on the other and opens into the dark
  out.x = e.x;
  out.z = e.z + kLeafHalf;
  out.swing = -e.nx;
  out.shut = {std::min(e.x, e.x - e.nx * 0.03), 0, e.z - kLeafHalf, std::max(e.x, e.x - e.nx * 0.03), kLeafTop, e.z + kLeafHalf};
  DoorBox d{W(out.piece, Surface::Metal), 0, -kLeafHalf, {e.nx, 0, 0}};
  const float v = static_cast<float>(0.9 + 0.2 * Hash01(e.x, e.z, 31u)); // a door like the others here
  d.Paint(0.44f * v, 0.53f * v, 0.53f * v);
  d.Box(-kLeafHalf, kLeafHalf, 0, kLeafTop, -0.03, 0.012, true);
  d.Paint(0.85f, 0.85f, 0.85f);
  const auto fitting = [&](double a, double b, double y0, double y1, double d0, double d1) { d.Box(std::min(a * e.nx, b * e.nx), std::max(a * e.nx, b * e.nx), y0, y1, d0, d1, true); };
  fitting(0.36, 0.43, 0.96, 1.14, 0.012, 0.022);  // lock plate
  fitting(0.31, 0.43, 1.05, 1.075, 0.022, 0.06);  // lever
  Settle(out.piece);
  return out;
}

Piece BuildExitPad(const World& w, const PadLook& look) {
  using namespace exitpad;
  Piece out;
  if (!HasExit(w)) return out;
  const ExitDoor e = ExitDoorOf(w);
  const V3 n{e.nx, 0, 0};
  DoorBox d{W(out, Surface::CarTrim), e.x, e.z - kOff, n}, steel{W(out, Surface::Metal), e.x, e.z - kOff, n};
  Writer glow = W(out, Surface::KeyGlow);
  const auto lit = [&](float r, float g, float b, float k) { glow.r = r * k; glow.g = g * k; glow.bl = b * k; };
  // a character `tall` metres high (the sheet's cells are 0.2 x 0.6 with one of 0.38 in them), cut close
  const auto sign = [&](int cell, double a, double y, double tall, double off) {
    const double k = tall / 0.38, half = 0.1 * k, up = 0.22 * k;
    MarkQuad(glow, cell, d.At(a - half, off), d.At(a + half, off), y - up, y + up, n, 0.5 - 0.22 / 0.6, 0.5 + 0.22 / 0.6);
  };
  steel.Paint(0.42f, 0.43f, 0.41f);
  steel.Box(-kPadHalf - 0.006, kPadHalf + 0.006, kPadLow - 0.006, kPadHigh + 0.006, 0, 0.008, true); // back plate
  steel.Box(-0.009, 0.009, kPadHigh, kHeight, 0, 0.018, false);                                      // its cable, up the wall
  d.Paint(0.030f, 0.031f, 0.032f);
  d.Box(-kPadHalf, kPadHalf, kPadLow, kPadHigh, 0.008, kPadThick - 0.007, true);
  // display and lamp
  const double top = kPadHigh - kEdge, mid = top - kScreenHigh / 2, across = kPadHalf - kEdge;
  d.Paint(0.008f, 0.010f, 0.009f);
  d.Box(-across, across, top - kScreenHigh, top, kPadThick - 0.007, kPadThick - 0.005, true);
  if (look.lamp == PadLamp::Wrong) lit(1.0f, 0.10f, 0.05f, 1); else lit(0.42f, 1.0f, 0.62f, 1);
  for (size_t k = 0; k < look.typed.size() && k < static_cast<size_t>(kMost); ++k) {
    const char ch = look.typed[k];
    sign(ch >= 'A' ? ch - 'A' : kMarkDigits + ch - '0', (static_cast<double>(k) - 1.45) * 0.024, mid, 0.023, kPadThick - 0.0046);
  }
  switch (look.lamp) {
    case PadLamp::Locked: lit(1.0f, 0.06f, 0.03f, 0.55f); break;
    case PadLamp::Wrong: lit(1.0f, 0.06f, 0.03f, 1.0f); break;
    case PadLamp::Dead: lit(1.0f, 0.06f, 0.03f, 0.04f); break;
    case PadLamp::Open: lit(0.10f, 1.0f, 0.25f, 1.0f); break;
  }
  MarkQuad(glow, kMarkSolid, d.At(across - 0.014, kPadThick - 0.0046), d.At(across - 0.006, kPadThick - 0.0046), mid - 0.004, mid + 0.004, n, 0.3, 0.7);
  // keys
  for (int place = 0; place < kKeys; ++place) {
    const int key = kLayout[place];
    const bool down = key == look.pressed, seen = key == look.aimed && look.lamp == PadLamp::Locked;
    const double a = AcrossOf(place), y = UpOf(place), face = down ? kPadThick - 0.004 : kPadThick;
    const float tone = seen ? 0.060f : 0.024f;
    d.Paint(tone, tone, tone);
    d.Box(a - kKeyHalf, a + kKeyHalf, y - kKeyHalf, y + kKeyHalf, kPadThick - 0.007, face, true);
    const float k = look.lamp == PadLamp::Dead ? 0.03f : seen || down ? 1.0f : 0.34f;
    if (key == kClearKey) lit(1.0f, 0.42f, 0.25f, k); else if (key == kEnterKey) lit(0.45f, 1.0f, 0.55f, k); else lit(0.86f, 0.95f, 0.86f, k);
    sign(key == kClearKey ? kMarkCross : key == kEnterKey ? kMarkEnter : key, a, y, 0.0145, face + 0.0004);
  }
  Settle(out);
  return out;
}

RegionBuild BuildBayRegion(const World& w, int region) {
  RegionBuild out;
  const RegionState& reg = w.Region(region);
  const RegionContent& c = reg.content;
  const Rect& R = reg.rect;
  out.region = region;
  out.version = reg.version;
  out.lens = Surface::TubeLens;
  out.movingWall = reg.hasMotion ? reg.motion.wall : -1;
  Piece& p = out.main;

  for (int k = 0; k < static_cast<int>(c.walls.size()); ++k) {
    const Wall& wl = c.walls[static_cast<size_t>(k)];
    WallPiece(k == out.movingWall ? out.moving : p, w, wl, wl.Horizontal() ? w.Neighbour(region, 0, -1) : w.Neighbour(region, -1, 0), region, OwnSkin(reg));
  }
  for (int side = 0; side < 2; ++side) LinePiece(p, w, region, side);

  // what fills the region from floor to slab: floor, slab, beams and pipes stop there
  std::vector<Rect> solid = c.blocks;
  for (const Passage& ps : c.passages) solid.push_back(Footprint(ps));
  const double damp = IsHall(reg) ? (reg.home == "storage" ? 0.8 : 1.0) : 0.45;
  Writer slab = W(p, Surface::ConcreteCeiling), floor = W(p, Surface::ConcreteFloor);
  slab.a = floor.a = static_cast<float>(damp);
  const Finish& fin = FinishOf(w, region);
  FloorPiece(p, w, region, solid, floor.a);
  FloorMarks(p, w, reg);
  if (reg.home == "parking") WheelStops(p, w, region);
  slab.r = slab.g = slab.bl = fin.slab * static_cast<float>(0.90 + 0.10 * Hash01(R.z0, R.x0, 14u));
  for (const Rect& r : FloorPieces(R, solid)) slab.Down(r.x0, r.z0, r.x1, r.z1, kHeight);
  slab.r = slab.g = slab.bl = 1;
  Collide(p, R, -kFloorDepth, 0);
  Collide(p, R, kHeight, kHeight + kCeilSlab);
  // folded passages: the same in every one of them, texture included, for the step from one into another
  for (const Passage& ps : c.passages) {
    Writer f = floor, s = slab;
    f.frame = s.frame = &ps;
    f.a = s.a = 0.45f;
    const Rect r = Footprint(ps);
    f.Up(r.x0, r.z0, r.x1, r.z1, 0);
    s.Down(r.x0, r.z0, r.x1, r.z1, kHeight);
    for (const Wall& wl : PassageWalls(ps)) ConcreteSolid(p, Thick(wl), false, &ps);
    Mouth m[2];
    Mouths(ps, m);
    for (const Mouth& q : m) {
      const double h = (kLaneP - kWallT) / 2;
      HeadPiece(p, std::abs(q.dx) > 0.5 ? Wall{q.x, q.z - h, q.x, q.z + h} : Wall{q.x - h, q.z, q.x + h, q.z}, kMouthH, nullptr, nullptr, 0, &ps);
    }
  }
  Beams(p, R, solid, fin.slab);
  Pipes(p, w, reg, solid);
  ClosedRooms(p, w, reg);
  for (const Pillar& pl : c.pillars) ColumnPiece(p, w, reg, pl);
  for (const Crate& k : c.crates) CratePiece(p, k);
  for (const Car& k : c.cars) {
    const bays::CarSize z = SizeOf(k.kind); // hardly any light gets under it
    FloorMark(p, kStainShade, k.x, k.z, z.length + 0.35, (z.width + 0.25) / (z.length + 0.35), CarTurn(k), 1);
  }

  const std::vector<Fixture> all = AllFixtures(c);
  const double lamp = LampHeight(w, region);
  std::vector<float> bright;
  for (int k = 0; k < static_cast<int>(all.size()); ++k) {
    const Fixture& f = all[static_cast<size_t>(k)];
    TubePiece(p, f, k, lamp, out.lenses);
    const double share = static_cast<size_t>(k) < c.fixtures.size() ? 1 : LevelOf(w).passageLight;
    bright.push_back(f.off ? 0.f : static_cast<float>(std::min(1.0, f.intensity * share)));
  }
  SetLensBrightness(p.surf[static_cast<size_t>(Surface::TubeLens)], out.lenses, bright);
  Settle(p);
  for (const Car& k : c.cars) CarPiece(p, k); // they touch nothing but the floor, and have been through that by themselves
  return out;
}

Piece BuildBayEdge(const World& w, int region, int side) {
  Piece p;
  const int owner = EdgeOwner(w, region, side);
  if (owner < 0) return p;
  for (const Wall& wl : EdgeWalls(w, region, side)) WallPiece(p, w, wl, region, owner, OwnSkin(w.Region(owner)));
  LinePiece(p, w, owner, side);
  Settle(p);
  return p;
}

Piece BuildBayShell(const World& w) {
  Piece p;
  for (const Solid& s : w.ShellSolids()) Collide(p, RectOf(s), 0, kHeight);
  // the outer walls, bay by bay in the finish of the part inside
  for (const RegionState& r : w.regions) {
    const Finish& f = FinishOf(w, r.index);
    const double in = kWallT / 2;
    const auto side = [&](double x0, double z0, double x1, double z1, V3 n, uint32_t salt) {
      PaintedFace(p, f, x0, z0, x1, z1, 0, kHeight, n, static_cast<float>(0.90 + 0.10 * Hash01(x0, z0, 9u)));
      if (r.home != "service") WallMarks(p, x0, z0, x1, z1, kHeight, n, salt);
    };
    if (r.i == 0) side(-kHalf + in, r.rect.z0, -kHalf + in, r.rect.z1, {1, 0, 0}, 5);
    if (r.i == w.grid.cols - 1) side(kHalf - in, r.rect.z0, kHalf - in, r.rect.z1, {-1, 0, 0}, 6);
    if (r.j == 0) side(r.rect.x0, -kHalf + in, r.rect.x1, -kHalf + in, {0, 0, 1}, 7);
    if (r.j == w.grid.rows - 1) side(r.rect.x0, kHalf - in, r.rect.x1, kHalf - in, {0, 0, -1}, 8);
  }
  Settle(p);
  return p;
}

} // namespace mesh
} // namespace yr
