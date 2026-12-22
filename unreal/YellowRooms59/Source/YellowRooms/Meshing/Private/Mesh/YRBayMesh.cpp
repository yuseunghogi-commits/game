// Level 1's meshes and collision: a concrete building, part car park and part warehouse (YRBays).
//
// The structure (floor, slab, beams, columns with their numbers, stall lines, pipes) follows from the
// region's place in the building and is the same after every rebuild. Walls, crates and which tubes
// are lit come from the region's content. The heads over openings are worked out from the walls:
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

void ConcreteSolid(Piece& p, const Rect& r, bool pour = true, const Passage* frame = nullptr) {
  Writer w = W(p, Surface::ConcreteWall);
  if (pour) Pour(w, r);
  w.frame = frame;
  Sides(w, r, 0, kHeight);
  Collide(p, r, 0, kHeight);
}
Rect Thick(const Wall& w) { return RectOf(WallSolid(w, -1)); }

/** The wall over an opening, and a steel frame around a door. */
void HeadPiece(Piece& p, const Wall& gap, double head, const Passage* frame = nullptr) {
  const Rect r = Thick(gap);
  Writer w = W(p, Surface::ConcreteWall);
  w.frame = frame;
  Sides(w, r, head, kHeight);
  w.r = w.g = w.bl = 0.8f;
  w.Down(r.x0, r.z0, r.x1, r.z1, head);
  Collide(p, r, head, kHeight);
  if (frame || gap.Length() > 2) return;
  Writer m = W(p, Surface::Metal);
  m.r = 0.50f; m.g = 0.54f; m.bl = 0.53f;
  constexpr double in = 0.02, lap = 0.05, out = 0.018;
  auto bar = [&](double a, double b, double y0, double y1, bool under) {
    if (gap.Horizontal()) m.BoxFaces(a, y0, r.z0 - out, b, y1, r.z1 + out, true, under);
    else m.BoxFaces(r.x0 - out, y0, a, r.x1 + out, y1, b, true, under);
  };
  const double a = gap.Horizontal() ? gap.x0 : gap.z0, b = gap.Horizontal() ? gap.x1 : gap.z1;
  bar(a - lap, a + in, 0, head + lap, false);
  bar(b - in, b + lap, 0, head + lap, false);
  bar(a + in, b - in, head - in, head + lap, true);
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

/** A round pipe along x or z, centred at (off, y): eight sides, smooth. */
void Pipe(Writer& w, bool alongX, double off, double y, double radius, double a, double b) {
  constexpr int n = 8;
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
  auto inside = [](const std::vector<Rect>& rs, double x, double z) { for (const Rect& r : rs) if (r.Contains(x, z)) return true; return false; };
  for (size_t j = 0; j + 1 < zs.size(); ++j)
    for (size_t i = 0; i + 1 < xs.size(); ++i) {
      const double mx = (xs[i] + xs[i + 1]) / 2, mz = (zs[j] + zs[j + 1]) / 2;
      if (inside(solid, mx, mz)) continue;
      const float *a = &shade[j * xs.size() + i], *b = a + xs.size();
      (inside(lines, mx, mz) ? line : f).Shaded({{xs[i], 0, zs[j]}, {xs[i + 1], 0, zs[j]}, {xs[i + 1], 0, zs[j + 1]}, {xs[i], 0, zs[j + 1]}}, {0, 1, 0}, a[0], a[1], b[1], b[0]);
    }
}

/** Beams: across the building on every row of columns, and along it over the columns. `solid`: where
 *  closed rooms and passages stand, which the beams run into. */
void Beams(Piece& p, const Rect& R, const std::vector<Rect>& solid) {
  Writer w = W(p, Surface::ConcreteCeiling);
  w.a = 0; // no damp on the beams
  const double c = R.Cx(), row = R.Cz();
  for (const Rect& b : FloorPieces({R.x0, row - kBeamHalf, R.x1, row + kBeamHalf}, solid)) {
    w.r = w.g = w.bl = 0.96f;
    Face(w, b.x0, b.z0, b.x1, b.z0, kBeam, kHeight, {0, 0, -1});
    Face(w, b.x0, b.z1, b.x1, b.z1, kBeam, kHeight, {0, 0, 1});
    w.Down(b.x0, b.z0, b.x1, b.z1, kBeam);
  }
  std::vector<Rect> cut = solid;
  cut.push_back({R.x0, row - kBeamHalf, R.x1, row + kBeamHalf}); // hidden inside the beam across
  for (int s = -1; s <= 1; s += 2)
    for (const Rect& b : FloorPieces({c + s * kColumnOff - kRibHalf, R.z0, c + s * kColumnOff + kRibHalf, R.z1}, cut)) {
      w.r = w.g = w.bl = 0.96f;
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

void ColumnPiece(Piece& p, const World& w, const RegionState& reg, const Pillar& pl) {
  const Rect r = RectOf(PillarSolid(pl, -1));
  Writer c = W(p, Surface::ConcreteWall);
  Pour(c, r);
  Sides(c, r, 0, kBandLow);
  Sides(c, r, kBandHigh, kHeight);
  Collide(p, r, 0, kHeight);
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
void OpenRoom(Piece& p, const Rect& b, const ExitDoor& e) {
  using namespace exitdoor;
  const double face = e.x, back = e.x - e.nx * kDepth, z0 = e.z - kLeafHalf, z1 = e.z + kLeafHalf;
  const Rect hole{std::min(face, back), z0, std::max(face, back), z1};
  for (const Rect& r : FloorPieces(b, {hole})) Collide(p, r, 0, kHeight);
  Collide(p, hole, kLeafTop, kHeight);
  Writer w = W(p, Surface::ConcreteWall);
  Pour(w, b);
  Face(w, b.x0, b.z0, b.x1, b.z0, 0, kHeight, {0, 0, -1});
  Face(w, b.x0, b.z1, b.x1, b.z1, 0, kHeight, {0, 0, 1});
  const double other = e.nx > 0 ? b.x0 : b.x1;
  Face(w, other, b.z0, other, b.z1, 0, kHeight, {-e.nx, 0, 0});
  Face(w, face, b.z0, face, z0, 0, kHeight, {e.nx, 0, 0});
  Face(w, face, z1, face, b.z1, 0, kHeight, {e.nx, 0, 0});
  Face(w, face, z0, face, z1, kLeafTop, kHeight, {e.nx, 0, 0});
  Writer k = W(p, Surface::HoleDark);
  k.Quad({face, 0, z0}, {back, 0, z0}, {back, kLeafTop, z0}, {face, kLeafTop, z0}, {0, 0, 1});
  k.Quad({face, 0, z1}, {back, 0, z1}, {back, kLeafTop, z1}, {face, kLeafTop, z1}, {0, 0, -1});
  k.Quad({back, 0, z0}, {back, 0, z1}, {back, kLeafTop, z1}, {back, kLeafTop, z0}, {e.nx, 0, 0});
  k.Up(hole.x0, z0, hole.x1, z1, 0);
  k.Down(hole.x0, z0, hole.x1, z1, kLeafTop);
}

/** Closed rooms along the service corridors: solid from floor to slab, some with a door. */
void ClosedRooms(Piece& p, const World& w, const RegionState& reg) {
  const double c = reg.rect.Cx();
  const bool leadsOut = reg.index == w.exit.region;
  const ExitDoor e = ExitDoorOf(w);
  for (const Rect& b : reg.content.blocks) {
    const bool way = leadsOut && Grow(b, 0.01).Contains(e.x - e.nx * 0.1, e.z);
    if (way && w.exit.open) OpenRoom(p, b, e);
    else ConcreteSolid(p, b);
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
  auto grey = [&] { m.r = 0.92f; m.g = 0.95f; m.bl = 0.92f; };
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
  for (const Wall& g : Openings(w, region, side)) HeadPiece(p, g, HeadOf(g));
}

} // namespace

ExitLeaf BuildExitLeaf(const World& w, ColumnNo shown) {
  using namespace exitdoor;
  ExitLeaf out;
  if (!HasExit(w)) return out;
  const ExitDoor e = ExitDoorOf(w);
  const V3 n{e.nx, 0, 0};
  // it hangs on the left as one faces it, the lever on the right, and opens into the dark
  out.x = e.x;
  out.z = e.z + e.nx * kLeafHalf;
  out.swing = -1;
  out.shut = {std::min(e.x, e.x - e.nx * 0.03), 0, e.z - kLeafHalf, std::max(e.x, e.x - e.nx * 0.03), kLeafTop, e.z + kLeafHalf};
  DoorBox d{W(out.piece, Surface::Metal), 0, -e.nx * kLeafHalf, n};
  d.Paint(0.44f, 0.53f, 0.53f);
  d.Box(-kLeafHalf, kLeafHalf, 0, kLeafTop, -0.03, 0.012, true);
  d.Paint(0.85f, 0.85f, 0.85f);
  d.Box(0.36, 0.43, 0.92, 1.10, 0.012, 0.024, true);  // lock plate
  d.Box(0.27, 0.43, 1.005, 1.035, 0.024, 0.065, true); // lever
  // the band of the columns hereabouts, on steel
  BandPaint(d.m, w.Region(w.exit.region));
  d.Box(-kLeafHalf, kLeafHalf, kPaintLow, kPaintHigh, 0.012, 0.0135, true);
  d.Paint(0.85f, 0.85f, 0.85f);
  Writer m = W(out.piece, Surface::ColumnMark);
  BandPaint(m, w.Region(w.exit.region));
  const auto mark = [&](int cell, double a, double b, double y0, double y1, double off, double v0, double v1) { MarkQuad(m, cell, d.At(a, off), d.At(b, off), y0, y1, n, v0, v1); };
  // a dial shows one character whole and a little of the ones before and after it
  constexpr double wide = 0.13, full = 0.30, part = 0.12, mid = (kPaintLow + kPaintHigh) / 2, crop = 0.12, frame = 0.018;
  const auto dial = [&](double at, double half, const std::vector<int>& before, const std::vector<int>& now, const std::vector<int>& after) {
    const float r = m.r, g = m.g, bl = m.bl;
    const auto row = [&](const std::vector<int>& cells, double y0, double y1, double v0, double v1, float tone) {
      m.r = r * tone; m.g = g * tone; m.bl = bl * tone;
      const double from = at - wide * static_cast<double>(cells.size()) / 2;
      mark(kMarkBlank, at - half, from, y0, y1, 0.018, 0, 1);
      mark(kMarkBlank, at + (at - from), at + half, y0, y1, 0.018, 0, 1);
      for (size_t i = 0; i < cells.size(); ++i) mark(cells[i], from + wide * static_cast<double>(i), from + wide * static_cast<double>(i + 1), y0, y1, 0.018, v0, v1);
    };
    const double cut = (1 - 2 * crop) * part / full;
    row(before, mid + full / 2, mid + full / 2 + part, 1 - crop - cut, 1 - crop, 0.45f);
    row(now, mid - full / 2, mid + full / 2, crop, 1 - crop, 1.f);
    row(after, mid - full / 2 - part, mid - full / 2, crop, crop + cut, 0.45f);
    m.r = r; m.g = g; m.bl = bl;
    const double low = mid - full / 2 - part, high = mid + full / 2 + part;
    d.Box(at - half - frame, at - half, low - frame, high + frame, 0.012, 0.034, true);
    d.Box(at + half, at + half + frame, low - frame, high + frame, 0.012, 0.034, true);
    d.Box(at - half, at + half, low - frame, low, 0.012, 0.034, true);
    d.Box(at - half, at + half, high, high + frame, 0.012, 0.034, true);
  };
  const int letters = 2 * w.grid.cols, numbers = w.grid.rows;
  const auto letter = [&](int k) { return std::vector<int>{(shown.letter + k + letters) % letters}; };
  const auto number = [&](int k) { return Digits((shown.number - 1 + k + numbers) % numbers + 1); };
  dial(kLetterAt, kLetterHalf, letter(-1), letter(0), letter(1));
  dial(kNumberAt, kNumberHalf, number(-1), number(0), number(1));
  std::vector<float>& wear = m.b.uv1; // worn, but never past reading
  for (size_t v = 0; v + 1 < wear.size(); v += 2) { wear[v] = static_cast<float>(kWholePaintU); wear[v + 1] = static_cast<float>(kWholePaintV); }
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

  for (int k = 0; k < static_cast<int>(c.walls.size()); ++k)
    ConcreteSolid(k == out.movingWall ? out.moving : p, Thick(c.walls[static_cast<size_t>(k)]));
  for (int side = 0; side < 2; ++side) LinePiece(p, w, region, side);

  // what fills the region from floor to slab: floor, slab, beams and pipes stop there
  std::vector<Rect> solid = c.blocks;
  for (const Passage& ps : c.passages) solid.push_back(Footprint(ps));
  const double damp = IsHall(reg) ? (reg.home == "storage" ? 0.8 : 1.0) : 0.45;
  Writer slab = W(p, Surface::ConcreteCeiling), floor = W(p, Surface::ConcreteFloor);
  slab.a = floor.a = static_cast<float>(damp);
  FloorPiece(p, w, region, solid, floor.a);
  if (reg.home == "parking") WheelStops(p, w, region);
  for (const Rect& r : FloorPieces(R, solid)) slab.Down(r.x0, r.z0, r.x1, r.z1, kHeight);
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
      HeadPiece(p, std::abs(q.dx) > 0.5 ? Wall{q.x, q.z - h, q.x, q.z + h} : Wall{q.x - h, q.z, q.x + h, q.z}, kMouthH, &ps);
    }
  }
  Beams(p, R, solid);
  Pipes(p, w, reg, solid);
  ClosedRooms(p, w, reg);
  for (const Pillar& pl : c.pillars) ColumnPiece(p, w, reg, pl);
  for (const Crate& k : c.crates) CratePiece(p, k);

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
  return out;
}

Piece BuildBayEdge(const World& w, int region, int side) {
  Piece p;
  const int owner = EdgeOwner(w, region, side);
  if (owner < 0) return p;
  for (const Wall& wl : EdgeWalls(w, region, side)) ConcreteSolid(p, Thick(wl));
  LinePiece(p, w, owner, side);
  return p;
}

Piece BuildBayShell(const World& w) {
  Piece p;
  for (const Solid& s : w.ShellSolids()) ConcreteSolid(p, RectOf(s), false);
  return p;
}

} // namespace mesh
} // namespace yr
