#include "Mesh/YRRegionMesh.h"

#include "Core/YRGeom.h"
#include "Core/YRBays.h"
#include "Core/YRPassage.h"
#include "Core/YRSeam.h"
#include "YRPlanMeshParts.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace yr {
namespace mesh {

using namespace parts;

namespace {

constexpr double kBaseH = 0.10;     // baseboard height
constexpr double kBaseT = 0.012;    // baseboard projection from the wall face
constexpr double kBaseC = 0.004;    // taken off its upper edge
constexpr double kTeeW = 0.024;     // exposed grid tee width
constexpr double kTeeD = 0.008;     // tee drop below the tile face
constexpr double kTeeUp = 0.009;    // how far its sides go up past the tile face: some panels lie a little higher
constexpr double kAngleW = 0.022;   // the angle along the walls that carries the edge of the ceiling
constexpr double kAngleT = 0.0012;  // the tees lie on it
constexpr double kFrameW = 0.03;    // troffer frame width
constexpr double kFrameD = 0.016;   // frame drop below the tile face (covers the tees under it)
constexpr double kLensUp = 0.010;   // lens recess: kCeil - kLensUp is below the tile, above the frame
constexpr int kArchSeg = 36;        // segments of an arch's curve
constexpr int kArchBoxes = 8;       // stepped collision boxes per arch spandrel

/** A wallpaper tint per wall: +-3 % value, a little warmer or cooler. Restrained imperfection. */
void PaperTint(Writer& w, const Rect& r) {
  const double h = Hash01(r.x0 + r.x1, r.z0 + r.z1, 7u);
  const float v = static_cast<float>(0.97 + 0.06 * h);
  const float warm = static_cast<float>(0.01 * (Hash01(r.z0, r.x0, 11u) - 0.5));
  w.r = v + warm; w.g = v; w.bl = v - warm;
}

/** The painted angle the ceiling's edge lies on, all round something that reaches it: seen from below, a thin line along the top of every wall.
    `ends`: 0 only along x, 1 only along z, 2 on all four sides. */
void Angle(Piece& p, const Rect& r, double own, int ends = 2) {
  Writer m = W(p, Surface::CeilingGrid);
  const double y = kCeil - kTeeD - kAngleT - own * .3, top = kCeil + kTeeUp; // two regions never have theirs in one plane
  const Rect o = Grow(r, kAngleW);
  const double x0 = ends == 0 ? r.x0 : o.x0, x1 = ends == 0 ? r.x1 : o.x1;
  if (ends != 1) for (double e : {-1.0, 1.0}) {
    const double in = e < 0 ? r.z0 : r.z1, out = e < 0 ? o.z0 : o.z1;
    m.Down(x0, std::min(in, out), x1, std::max(in, out), y);
    m.Quad({x0, y, out}, {x1, y, out}, {x1, top, out}, {x0, top, out}, {0, 0, e});
  }
  if (ends != 0) for (double e : {-1.0, 1.0}) {
    const double in = e < 0 ? r.x0 : r.x1, out = e < 0 ? o.x0 : o.x1;
    m.Down(std::min(in, out), r.z0, std::max(in, out), r.z1, y);
    const double a = ends == 1 ? r.z0 : o.z0, b = ends == 1 ? r.z1 : o.z1;
    m.Quad({out, y, a}, {out, y, b}, {out, top, b}, {out, top, a}, {e, 0, 0});
  }
}

/** A straight solid (wall or pier) full height, its baseboard, and its collision box; `paper`: the wall whose shade of paper it has; `out`: how much fuller it stands. */
void SolidBlock(Piece& p, const Rect& of, const Rect* paper, double out = 0) {
  const Rect r{of.x0 - out, of.z0 - out, of.x1 + out, of.z1 + out};
  Writer wall = W(p, Surface::Wallpaper);
  if (paper) PaperTint(wall, *paper);
  wall.BoxFaces(r.x0, 0, r.z0, r.x1, kCeil, r.z1, false, false);
  Writer base = W(p, Surface::Baseboard);
  const Rect a = Grow(r, kBaseT), b = Grow(r, kBaseT - kBaseC);
  const double low = kBaseH - kBaseC, up = std::sqrt(.5);
  base.BoxFaces(a.x0, 0, a.z0, a.x1, low, a.z1, false, false);
  base.Quad({a.x0, low, a.z0}, {a.x1, low, a.z0}, {b.x1, kBaseH, b.z0}, {b.x0, kBaseH, b.z0}, {0, up, -up});
  base.Quad({a.x0, low, a.z1}, {a.x1, low, a.z1}, {b.x1, kBaseH, b.z1}, {b.x0, kBaseH, b.z1}, {0, up, up});
  base.Quad({a.x0, low, a.z0}, {a.x0, low, a.z1}, {b.x0, kBaseH, b.z1}, {b.x0, kBaseH, b.z0}, {-up, up, 0});
  base.Quad({a.x1, low, a.z0}, {a.x1, low, a.z1}, {b.x1, kBaseH, b.z1}, {b.x1, kBaseH, b.z0}, {up, up, 0});
  base.Up(b.x0, b.z0, b.x1, b.z1, kBaseH);
  Angle(p, r, out);
  Collide(p, of, 0, kCeil);
}

void WallPiece(Piece& p, const Wall& w, double out) {
  const Rect r = RectOf(WallSolid(w, -1));
  SolidBlock(p, r, &r, out);
}

/** An arch wall: piers as blocks; above each opening two spandrel faces and a curved soffit. */
void ArchPiece(Piece& p, const ArchWall& a, double out) {
  std::vector<Rect> piers;
  BlockRects(ArchSolid(a, -1), piers);
  Rect whole = piers.empty() ? Rect{} : piers.front();
  for (const Rect& r : piers) whole = {std::min(whole.x0, r.x0), std::min(whole.z0, r.z0), std::max(whole.x1, r.x1), std::max(whole.z1, r.z1)};
  for (const Rect& r : piers)
    if (r.W() > 1e-3 && r.D() > 1e-3) SolidBlock(p, r, &whole, out);
  const double h = a.t / 2 + out;
  auto At = [&](double s, double off, double y) { return a.alongX ? V3{s, y, a.at + off} : V3{a.at + off, y, s}; };
  const V3 nPlus = a.alongX ? V3{0, 0, 1} : V3{1, 0, 0};
  Writer wall = W(p, Surface::Wallpaper);
  PaperTint(wall, whole);
  for (const Arch& ar : a.arches) {
    const double R = ar.w / 2;
    auto Hgt = [&](double u) { const double d = u - ar.c; return std::min(kCeil, ar.spring + std::sqrt(std::max(0.0, R * R - d * d))); };
    // round the curve by equal turns; its paper goes on from the jambs, and the two strips meet at the crown
    struct Turn { double u, y, run; V3 n; };
    const auto Round = [&](int k) {
      const double t = kPi * k / kArchSeg, c = std::cos(t), s = std::sin(t), in = R - out; // it springs from the jambs, which stand that much fuller
      return Turn{ar.c - in * c, std::min(kCeil, ar.spring + in * s), ar.spring + in * std::min(t, kPi - t), a.alongX ? V3{c, -s, 0} : V3{0, -s, c}};
    };
    for (int k = 0; k < kArchSeg; ++k) {
      const Turn t0 = Round(k), t1 = Round(k + 1);
      if (kCeil - std::min(t0.y, t1.y) <= 1e-4) continue;
      for (double side : {-h, h}) {
        const V3 n = side > 0 ? nPlus : V3{-nPlus.x, -nPlus.y, -nPlus.z};
        wall.Quad(At(t0.u, side, t0.y), At(t1.u, side, t1.y), At(t1.u, side, kCeil), At(t0.u, side, kCeil), n);
      }
      wall.Push(At(t0.u, -h, t0.y), t0.n, a.at - h, -t0.run);
      wall.Push(At(t1.u, -h, t1.y), t1.n, a.at - h, -t1.run);
      wall.Push(At(t1.u, h, t1.y), t1.n, a.at + h, -t1.run);
      wall.Push(At(t0.u, h, t0.y), t0.n, a.at + h, -t0.run);
      wall.Close(At(t0.u, -h, t0.y), At(t1.u, -h, t1.y), At(t1.u, h, t1.y), t0.n);
    }
    // the ceiling's angle runs on over the opening, where there is wall left to carry it
    constexpr int kRuns = 16;
    for (int k = 0; k < kRuns; ++k) {
      const double u0 = ar.c - R + ar.w * k / kRuns, u1 = ar.c - R + ar.w * (k + 1) / kRuns;
      if (kCeil - std::max(Hgt(u0), Hgt(u1)) < .03) continue;
      Angle(p, a.alongX ? Rect{u0, a.at - h, u1, a.at + h} : Rect{a.at - h, u0, a.at + h, u1}, out, a.alongX ? 0 : 1);
    }
    // collision: stepped boxes under the curve, each at the lowest soffit height over its span
    for (int k = 0; k < kArchBoxes; ++k) {
      const double u0 = ar.c - R + ar.w * k / kArchBoxes, u1 = ar.c - R + ar.w * (k + 1) / kArchBoxes;
      const double y0 = std::min(Hgt(u0), Hgt(u1));
      if (kCeil - y0 < 1e-3) continue;
      const Rect r = a.alongX ? Rect{u0, a.at - h, u1, a.at + h} : Rect{a.at - h, u0, a.at + h, u1};
      Collide(p, r, y0, kCeil);
    }
  }
}

void PillarPiece(Piece& p, const Pillar& pl) { SolidBlock(p, RectOf(PillarSolid(pl, -1)), nullptr); }

/** The footprint of a troffer on the ceiling grid. */
Rect FixtureRect(const Fixture& f) {
  const double hx = f.alongX ? kTile : kTile / 2, hz = f.alongX ? kTile / 2 : kTile;
  return {f.x - hx, f.z - hz, f.x + hx, f.z + hz};
}

bool InsideAny(const std::vector<Rect>& rs, double x, double z) {
  for (const Rect& r : rs) if (x > r.x0 && x < r.x1 && z > r.z0 && z < r.z1) return true;
  return false;
}

/**
 * Ceiling: one quad per 0.6 m tile (world grid, clipped to the region), tiles under a troffer left
 * out; the exposed tees on every grid line, interrupted where they would cross a troffer.
 */
void CeilingPiece(Piece& p, const Rect& rect, const std::vector<Rect>& troffers, const std::vector<CeilingThing>& things = {}) {
  Writer tile = W(p, Surface::CeilingTile);
  std::vector<Rect> gone = troffers;
  for (const CeilingThing& t : things) if (t.InPlace()) gone.push_back(t.at);
  // round an outlet the panels are grey with what the air left on them
  const auto Clean = [&](double x, double z) {
    for (const CeilingThing& t : things) if (t.kind == CeilingThing::Outlet && PointGap(t.at, x, z) < .02) return .80f + .08f * static_cast<float>(t.luck);
    return 1.f;
  };
  const int i0 = static_cast<int>(std::floor(rect.x0 / kTile)), i1 = static_cast<int>(std::ceil(rect.x1 / kTile));
  const int k0 = static_cast<int>(std::floor(rect.z0 / kTile)), k1 = static_cast<int>(std::ceil(rect.z1 / kTile));
  for (int k = k0; k < k1; ++k)
    for (int i = i0; i < i1; ++i) {
      const double x0 = std::max(rect.x0, i * kTile), x1 = std::min(rect.x1, (i + 1) * kTile);
      const double z0 = std::max(rect.z0, k * kTile), z1 = std::min(rect.z1, (k + 1) * kTile);
      if (x1 - x0 < 1e-6 || z1 - z0 < 1e-6) continue;
      // panels age unevenly: most within a few percent, the odd one visibly yellowed
      const double h = Hash01(i * kTile, k * kTile, 3u);
      const double stain = h > 0.965 ? 0.10 + 0.08 * Hash01(k * kTile, i * kTile, 5u) : 0.0;
      const float v = static_cast<float>(0.95 + 0.05 * Hash01(i * kTile, k * kTile, 4u) - stain * 0.5);
      tile.r = v; tile.g = static_cast<float>(v - stain * 0.35); tile.bl = static_cast<float>(v - stain);
      // and few lie quite level: one side of them rests higher, now and then by several millimetres
      const double luck = Hash01(i * kTile, k * kTile, 21u), way = 6.283185307 * Hash01(k * kTile, i * kTile, 22u);
      const double most = luck > .95 ? .0075 : luck > .75 ? .0035 : .0012, gx = most * std::cos(way) / (kTile * 1.4143), gz = most * std::sin(way) / (kTile * 1.4143);
      const double cx = (i + .5) * kTile, cz = (k + .5) * kTile, mid = (std::abs(gx) + std::abs(gz)) * kTile / 2;
      const V3 down = Norm({gx, -1, gz});
      const auto At = [&](double x, double z) { return V3{x, kCeil + mid + gx * (x - cx) + gz * (z - cz), z}; };
      // passage troffers sit on their own grid: cut every troffer footprint out of the tile
      for (const Rect& q : FloorPieces({x0, z0, x1, z1}, gone)) {
        const V3 at[4] = {At(q.x0, q.z0), At(q.x1, q.z0), At(q.x1, q.z1), At(q.x0, q.z1)};
        tile.Shaded(at, down, Clean(q.x0, q.z0), Clean(q.x1, q.z0), Clean(q.x1, q.z1), Clean(q.x0, q.z1));
      }
      for (const CeilingThing& t : things) if (std::abs(t.at.Cx() - cx) < .1 && std::abs(t.at.Cz() - cz) < .1) CeilingThingPiece(p, t, At(cx, cz).y);
    }
  Writer tee = W(p, Surface::CeilingGrid);
  const double hw = kTeeW / 2, y = kCeil - kTeeD, top = kCeil + kTeeUp;
  auto Strip = [&](bool alongX, double line, double a, double b) {
    if (b - a < 1e-4) return;
    if (alongX) {
      tee.Down(a, line - hw, b, line + hw, y);
      tee.Quad({a, y, line - hw}, {b, y, line - hw}, {b, top, line - hw}, {a, top, line - hw}, {0, 0, -1});
      tee.Quad({a, y, line + hw}, {b, y, line + hw}, {b, top, line + hw}, {a, top, line + hw}, {0, 0, 1});
    } else {
      tee.Down(line - hw, a, line + hw, b, y);
      tee.Quad({line - hw, y, a}, {line - hw, y, b}, {line - hw, top, b}, {line - hw, top, a}, {-1, 0, 0});
      tee.Quad({line + hw, y, a}, {line + hw, y, b}, {line + hw, top, b}, {line + hw, top, a}, {1, 0, 0});
    }
  };
  // a run of tee, minus the stretches that would cross a troffer (one whose footprint straddles
  // the line); tees along a troffer's edge stay, the frame laps over them
  auto Run = [&](bool alongX, double line, double a, double b) {
    std::vector<std::pair<double, double>> cuts;
    for (const Rect& r : troffers) {
      const double lo = alongX ? r.z0 : r.x0, hi = alongX ? r.z1 : r.x1;
      if (line + hw <= lo + 1e-6 || line - hw >= hi - 1e-6) continue;
      cuts.emplace_back(alongX ? r.x0 : r.z0, alongX ? r.x1 : r.z1);
    }
    std::sort(cuts.begin(), cuts.end());
    double cur = a;
    for (const auto& c : cuts) {
      if (c.second <= cur || c.first >= b) continue;
      Strip(alongX, line, cur, std::min(b, c.first));
      cur = std::max(cur, c.second);
    }
    Strip(alongX, line, cur, b);
  };
  // lines of constant z (running along x), then of constant x; split into runs around troffers
  for (int pass = 0; pass < 2; ++pass) {
    const bool alongX = pass == 0;
    const int l0 = alongX ? k0 : i0, l1 = alongX ? k1 : i1;
    const int c0 = alongX ? i0 : k0, c1 = alongX ? i1 : k1;
    for (int l = l0; l <= l1; ++l) {
      const double line = l * kTile;
      if (alongX ? (line < rect.z0 - 1e-9 || line >= rect.z1 - 1e-9) : (line < rect.x0 - 1e-9 || line >= rect.x1 - 1e-9)) continue;
      bool open = false;
      double start = 0, end = 0;
      for (int c = c0; c < c1; ++c) {
        const double a = std::max(alongX ? rect.x0 : rect.z0, c * kTile), b = std::min(alongX ? rect.x1 : rect.z1, (c + 1) * kTile);
        if (b - a < 1e-6) continue;
        const double m = (a + b) / 2;
        const bool covered = alongX ? InsideAny(troffers, m, line) : InsideAny(troffers, line, m);
        if (covered) {
          if (open) Run(alongX, line, start, end);
          open = false;
        } else {
          if (!open) start = a;
          open = true;
          end = b;
        }
      }
      if (open) Run(alongX, line, start, end);
    }
  }
}

/** A troffer: a frame around the opening, two lamp-divider bars, and the lens (its own buffer). */
void TrofferPiece(Piece& p, const Fixture& f, int index, std::vector<LensRef>& lenses) {
  const Rect r = FixtureRect(f);
  Writer frame = W(p, Surface::TrofferHousing);
  const double y = kCeil - kFrameD;
  const double fw = kFrameW;
  // frame: four flat bands with inner and outer lips
  auto Band = [&](double x0, double z0, double x1, double z1) {
    frame.BoxFaces(x0, y, z0, x1, kCeil + kTeeUp, z1, false, true);
  };
  Band(r.x0, r.z0, r.x1, r.z0 + fw);
  Band(r.x0, r.z1 - fw, r.x1, r.z1);
  Band(r.x0, r.z0 + fw, r.x0 + fw, r.z1 - fw);
  Band(r.x1 - fw, r.z0 + fw, r.x1, r.z1 - fw);
  // two thin bars along the long axis split the lens into three lamp bays
  const double bw = 0.012, by = kCeil - kLensUp - 0.006;
  for (int k = 1; k <= 2; ++k) {
    if (f.alongX) {
      const double z = r.z0 + (r.D()) * k / 3.0;
      frame.BoxFaces(r.x0 + fw, by, z - bw / 2, r.x1 - fw, kCeil - kLensUp, z + bw / 2, false, true);
    } else {
      const double x = r.x0 + (r.W()) * k / 3.0;
      frame.BoxFaces(x - bw / 2, by, r.z0 + fw, x + bw / 2, kCeil - kLensUp, r.z1 - fw, false, true);
    }
  }
  // the lens, recessed inside the frame; its vertex colour red is set by SetLensBrightness
  Writer lens = W(p, Surface::TrofferLens);
  Buffer& lb = p.surf[static_cast<int>(Surface::TrofferLens)];
  LensRef ref;
  ref.fixture = index;
  ref.first = static_cast<uint32_t>(lb.Verts());
  const double ly = kCeil - kLensUp;
  lens.Down(r.x0 + fw, r.z0 + fw, r.x1 - fw, r.z1 - fw, ly);
  // the lens texture runs 0..1 across the short side (u) and along the long side (v)
  for (uint32_t v = ref.first; v < static_cast<uint32_t>(lb.Verts()); ++v) {
    const double px = lb.pos[v * 3], pz = lb.pos[v * 3 + 2];
    const double ux = (px - (r.x0 + fw)) / (r.W() - 2 * fw), uz = (pz - (r.z0 + fw)) / (r.D() - 2 * fw);
    lb.uv0[v * 2] = static_cast<float>(f.alongX ? uz : ux);
    lb.uv0[v * 2 + 1] = static_cast<float>(f.alongX ? ux : uz);
  }
  // the recess walls between the frame's inner edge and the lens read as part of the housing
  frame.Quad({r.x0 + fw, y, r.z0 + fw}, {r.x1 - fw, y, r.z0 + fw}, {r.x1 - fw, ly, r.z0 + fw}, {r.x0 + fw, ly, r.z0 + fw}, {0, 0, 1});
  frame.Quad({r.x0 + fw, y, r.z1 - fw}, {r.x1 - fw, y, r.z1 - fw}, {r.x1 - fw, ly, r.z1 - fw}, {r.x0 + fw, ly, r.z1 - fw}, {0, 0, -1});
  frame.Quad({r.x0 + fw, y, r.z0 + fw}, {r.x0 + fw, y, r.z1 - fw}, {r.x0 + fw, ly, r.z1 - fw}, {r.x0 + fw, ly, r.z0 + fw}, {1, 0, 0});
  frame.Quad({r.x1 - fw, y, r.z0 + fw}, {r.x1 - fw, y, r.z1 - fw}, {r.x1 - fw, ly, r.z1 - fw}, {r.x1 - fw, ly, r.z0 + fw}, {-1, 0, 0});
  ref.count = static_cast<uint32_t>(lb.Verts()) - ref.first;
  lenses.push_back(ref);
}

void HolePiece(Piece& p, const Rect& h) {
  HoleSection(p, h);
  // an invisible lid below the rim: the player steps down into the hole, not through the world
  Collide(p, h, kLidBottom, kLidTop);
}

} // namespace

void Buffer::Clear() { pos.clear(); nrm.clear(); uv0.clear(); uv1.clear(); col.clear(); sun.clear(); way.clear(); idx.clear(); }

bool Piece::Empty() const {
  for (const Buffer& b : surf) if (!b.Empty()) return false;
  return collision.empty();
}

const char* SurfaceName(Surface s) {
  switch (s) {
    case Surface::Wallpaper: return "Wallpaper";
    case Surface::Baseboard: return "Baseboard";
    case Surface::Carpet: return "Carpet";
    case Surface::CeilingTile: return "CeilingTile";
    case Surface::CeilingGrid: return "CeilingGrid";
    case Surface::HoleDark: return "HoleDark";
    case Surface::TrofferHousing: return "TrofferHousing";
    case Surface::TrofferLens: return "TrofferLens";
    case Surface::ConcreteFloor: return "ConcreteFloor";
    case Surface::RoadPaint: return "RoadPaint";
    case Surface::ConcreteWall: return "ConcreteWall";
    case Surface::ConcreteCeiling: return "ConcreteCeiling";
    case Surface::ColumnMark: return "ColumnMark";
    case Surface::Metal: return "Metal";
    case Surface::Timber: return "Timber";
    case Surface::TubeLens: return "TubeLens";
    case Surface::BlockWall: return "BlockWall";
    case Surface::Stain: return "Stain";
    case Surface::CarPaint: return "CarPaint";
    case Surface::CarGlass: return "CarGlass";
    case Surface::CarTrim: return "CarTrim";
    case Surface::KeyGlow: return "KeyGlow";
    case Surface::PeelPaint: return "PeelPaint";
    case Surface::BrickWall: return "BrickWall";
    case Surface::PipeWrap: return "PipeWrap";
    case Surface::RustMetal: return "RustMetal";
    case Surface::WarmTube: return "WarmTube";
    case Surface::BellPaper: return "BellPaper";
    case Surface::WovenCarpet: return "WovenCarpet";
    case Surface::Panelling: return "Panelling";
    case Surface::Parquet: return "Parquet";
    case Surface::Picture: return "Picture";
    case Surface::Wood: return "Wood";
    case Surface::Plaster: return "Plaster";
    case Surface::Tile: return "Tile";
    case Surface::Cloth: return "Cloth";
    case Surface::Gloss: return "Gloss";
    case Surface::ShadeGlass: return "ShadeGlass";
    case Surface::Plate: return "Plate";
    case Surface::FloorTile: return "FloorTile";
    case Surface::Louvre: return "Louvre";
    case Surface::Books: return "Books";
    case Surface::Ground: return "Ground";
    case Surface::Chalk: return "Chalk";
    case Surface::WindowGlass: return "WindowGlass";
    case Surface::Terrazzo: return "Terrazzo";
    case Surface::Panels: return "Panels";
    case Surface::Moss: return "Moss";
    case Surface::Foliage: return "Foliage";
    case Surface::Goods: return "Goods";
    case Surface::Display: return "Display";
    case Surface::SignBox: return "SignBox";
    case Surface::Inlay: return "Inlay";
    case Surface::Poster: return "Poster";
    case Surface::Water: return "Water";
    case Surface::Siding: return "Siding";
    case Surface::Shingle: return "Shingle";
    case Surface::Asphalt: return "Asphalt";
    case Surface::Paving: return "Paving";
    case Surface::Lawn: return "Lawn";
    case Surface::Hedge: return "Hedge";
    case Surface::Crown: return "Crown";
    case Surface::Panes: return "Panes";
    case Surface::Waysign: return "Waysign";
    case Surface::PoolTile: return "PoolTile";
    case Surface::Mosaic: return "Mosaic";
    case Surface::Ripple: return "Ripple";
    case Surface::MossBed: return "MossBed";
    case Surface::LimeWall: return "LimeWall";
    case Surface::Drape: return "Drape";
    case Surface::Paper: return "Paper";
    case Surface::PileCarpet: return "PileCarpet";
    case Surface::Slab: return "Slab";
    case Surface::Damask: return "Damask";
    case Surface::Oil: return "Oil";
    case Surface::Bark: return "Bark";
    case Surface::Rock: return "Rock";
    case Surface::Mirror: return "Mirror";
    case Surface::Glass: return "Glass";
    case Surface::Skin: return "Skin";
    case Surface::Hair: return "Hair";
    case Surface::Grin: return "Grin";
    case Surface::Mud: return "Mud";
    case Surface::Sea: return "Sea";
    default: return "?";
  }
}

double RepeatMetres(Surface s) {
  switch (s) {
    case Surface::Wallpaper: return 1.0; // Art/YRAssetGen.cpp: 1024 px per repeat
    case Surface::Carpet: return 0.8;
    case Surface::CeilingTile: return kTile;
    case Surface::ConcreteFloor: case Surface::RoadPaint: return 2.0;
    case Surface::ConcreteWall: case Surface::ConcreteCeiling: return 2.4;
    case Surface::Metal: return 1.5;
    case Surface::Timber: return 1.12;
    case Surface::BlockWall: return 1.6;
    case Surface::CarPaint: case Surface::CarGlass: return 1.5;
    case Surface::PeelPaint: return 3.6;
    case Surface::BrickWall: return 1.2;
    case Surface::PipeWrap: return 1.6;
    case Surface::BellPaper: return 0.6;
    case Surface::Panelling: return kPanelHigh;
    case Surface::Wood: return 1.2;
    case Surface::Plaster: return 2.0;
    case Surface::Tile: return 0.8;
    case Surface::Cloth: return 0.4;
    case Surface::FloorTile: return 0.8;
    case Surface::Louvre: return 0.5;
    case Surface::Books: return 1.2;
    case Surface::Ground: return 2.4;
    case Surface::Terrazzo: case Surface::Panels: case Surface::Moss: case Surface::Goods: return 1.2;
    case Surface::Siding: case Surface::Shingle: case Surface::Paving: case Surface::Hedge: return 1.2;
    case Surface::Asphalt: return 2.4;
    case Surface::Lawn: return 1.6;
    case Surface::PoolTile: return 1.2;
    case Surface::Mosaic: return 0.6;
    case Surface::Ripple: return kRippleRepeat;
    case Surface::MossBed: return 2.3;
    case Surface::LimeWall: return 2.4;
    case Surface::Drape: return 0.6;
    case Surface::PileCarpet: return 0.8;
    case Surface::Slab: return 2.4;
    case Surface::Damask: return 1.2;
    case Surface::Oil: return .8;
    case Surface::Bark: return 1.2;
    case Surface::Rock: return 1.5;
    case Surface::Mud: return 2.5;
    case Surface::Sea: return 5.0;
    case Surface::Skin: return .16;
    case Surface::Hair: return .10;
    default: return 1.0;
  }
}

double SheetMetres(int cell) {
  switch (cell) {
    case kSheetNote: case kSheetLetter: case kSheetMagazine: return .28;
    case kSheetPhoto: case kSheetPostcard: case kSheetReceipt: return .16;
    case kSheetCard: return .11;
    case kSheetTag: return .13;
    case kSheetPlan: return .75;
    case kSheetHours: case kSheetGroup: return .55;
    case kSheetNews: return .46;
    case kSheetSpread: return .80;
    case kSheetTorn: case kSheetTornTall: case kSheetBricks: return 1.0;
    case kSheetTiles: return .435; // of tiles 0.1 m wide
    case kSheetMind: case kSheetNoRunning: return .40;
    case kSheetWet: return .62;
    case kSheetMenu: return .80;
    case kSheetMap: return 1.30;
    case kSheetPlant: return .90;
    case kSheetShreds: return .80;
    case kSheetRules: return .52;
    case kSheetDeep: return .60;
    default: return .34; // a page
  }
}

namespace {
struct PrintGrid { int x, y, w, h, across, n; }; // texels of a sheet 2048 by 1024
PrintGrid GridOf(Printed what) {
  switch (what) {
    case Printed::Can: return {0, 0, 256, 128, 4, 8};
    case Printed::Bottle: return {0, 256, 256, 128, 4, 8};
    case Printed::Bag: return {1024, 0, 256, 256, 4, 8};
    case Printed::Bar: return {0, 512, 256, 64, 2, 16};
    case Printed::Carton: return {512, 512, 128, 256, 4, 8};
    case Printed::Header: return {1024, 512, 512, 128, 2, 3}; // drinks, tickets, snacks
    case Printed::Key: return {1024, 768, 32, 32, 4, 16};
    case Printed::Screen: return {1024, 896, 128, 64, 1, 2};
    case Printed::Card: return {1152, 768, 64, 32, 4, 32};
    case Printed::Notice: return {1408, 768, 128, 128, 1, 1};
    case Printed::Blank: return {1408, 896, 128, 128, 1, 1};
    case Printed::Decal: return {1536, 640, 512, 128, 1, 1};
    case Printed::Speaker: return {1536, 768, 256, 256, 1, 1};
    default: return {1792, 768, 256, 256, 1, 1};
  }
}
} // namespace
int PrintsOf(Printed what) { return GridOf(what).n; }
SheetPlace PrintedAt(Printed what, int k) {
  const PrintGrid g = GridOf(what);
  const int at = (k % g.n + g.n) % g.n, x = g.x + at % g.across * g.w, y = g.y + at / g.across * g.h;
  constexpr double kIn = .75; // of a texel
  return {(x + kIn) / 2048, (y + kIn) / 1024, (x + g.w - kIn) / 2048, (y + g.h - kIn) / 1024};
}

bool Used(Surface s, Layout layout) {
  if (s == Surface::Rock) return layout == Layout::Sea;
  if (s == Surface::Mirror) return layout == Layout::Inn || layout == Layout::Mall || layout == Layout::Suburb || layout == Layout::Pools || layout == Layout::Court || layout == Layout::Metro || layout == Layout::Port;
  if (s == Surface::Bark) return layout == Layout::Suburb || layout == Layout::School || layout == Layout::Mall || layout == Layout::Port || layout == Layout::Court;
  if (layout == Layout::School && (s == Surface::Crown || s == Surface::Foliage)) return true; // the bare trees of its yards, and what they have let fall
  if (s == Surface::Glass) return layout == Layout::Metro || layout == Layout::Port || layout == Layout::Museum || layout == Layout::Mall || layout == Layout::Court;
  if (layout == Layout::Drift)
    switch (s) {
      case Surface::Wallpaper: case Surface::Carpet: case Surface::CeilingTile: case Surface::TrofferLens: case Surface::ConcreteWall:
      case Surface::Wood: case Surface::Plaster: case Surface::Paper: case Surface::PileCarpet: return true;
      default: return false;
    }
  if (layout == Layout::Stairs)
    switch (s) {
      case Surface::ConcreteFloor: case Surface::ConcreteWall: case Surface::ConcreteCeiling: case Surface::Metal: case Surface::Timber: case Surface::TubeLens: case Surface::BlockWall: case Surface::Stain:
      case Surface::CarTrim: case Surface::PeelPaint: case Surface::BrickWall: case Surface::PipeWrap: case Surface::RustMetal: case Surface::WarmTube: case Surface::Wood:
      case Surface::Plaster: case Surface::Cloth: case Surface::Gloss: case Surface::Paper: return true;
      default: return false;
    }
  if (layout == Layout::Sea)
    switch (s) {
      case Surface::ConcreteFloor: case Surface::ConcreteWall: case Surface::Metal: case Surface::Timber: case Surface::TubeLens: case Surface::Stain: case Surface::CarPaint: case Surface::CarGlass:
      case Surface::CarTrim: case Surface::BrickWall: case Surface::RustMetal: case Surface::Wood: case Surface::Plaster: case Surface::Tile: case Surface::Cloth: case Surface::Gloss:
      case Surface::ShadeGlass: case Surface::Terrazzo: case Surface::Shingle: case Surface::Mud: case Surface::Sea: return true;
      default: return false;
    }
  if (layout == Layout::Port)
    switch (s) {
      case Surface::HoleDark: case Surface::ConcreteFloor: case Surface::ConcreteWall: case Surface::ConcreteCeiling: case Surface::Metal: case Surface::Timber: case Surface::TubeLens: case Surface::BlockWall:
      case Surface::Stain: case Surface::CarTrim: case Surface::PeelPaint: case Surface::BrickWall: case Surface::RustMetal: case Surface::Wood: case Surface::Plaster: case Surface::Tile:
      case Surface::Cloth: case Surface::Gloss: case Surface::Louvre: case Surface::Ground: case Surface::WindowGlass: case Surface::Panels: case Surface::Display: case Surface::Poster:
      case Surface::Books: case Surface::Goods: case Surface::Foliage: case Surface::Paper: case Surface::PileCarpet: case Surface::Slab: return true;
      default: return false;
    }
  if (layout == Layout::Museum)
    switch (s) {
      case Surface::HoleDark: case Surface::RustMetal: case Surface::ConcreteFloor: case Surface::ConcreteWall: case Surface::ConcreteCeiling: case Surface::Metal: case Surface::Timber: case Surface::BlockWall: case Surface::Stain: case Surface::CarTrim:
      case Surface::BellPaper: case Surface::WovenCarpet: case Surface::Panelling: case Surface::Parquet: case Surface::Wood: case Surface::Plaster: case Surface::Cloth: case Surface::Gloss:
      case Surface::ShadeGlass: case Surface::Books: case Surface::Ground: case Surface::WindowGlass: case Surface::Terrazzo: case Surface::MossBed: case Surface::LimeWall: case Surface::Paper:
      case Surface::Slab: case Surface::Damask: case Surface::Oil: return true;
      default: return false;
    }
  if (layout == Layout::Metro)
    switch (s) {
      case Surface::HoleDark: case Surface::ConcreteFloor: case Surface::ConcreteWall: case Surface::ConcreteCeiling: case Surface::Metal: case Surface::Timber: case Surface::TubeLens: case Surface::BlockWall:
      case Surface::Stain: case Surface::CarPaint: case Surface::CarTrim: case Surface::PeelPaint: case Surface::BrickWall: case Surface::RustMetal: case Surface::WarmTube:
      case Surface::Wood: case Surface::Plaster: case Surface::Tile: case Surface::Cloth: case Surface::Gloss: case Surface::FloorTile: case Surface::Louvre: case Surface::Ground: case Surface::WindowGlass:
      case Surface::Terrazzo: case Surface::Panels: case Surface::Display: case Surface::Poster: case Surface::Paving: case Surface::Mosaic: case Surface::Paper: return true;
      default: return false;
    }
  if (s >= Surface::Mud && !(layout == Layout::Court && (s == Surface::Slab || s == Surface::Damask))) return false;
  if (s == Surface::PileCarpet) return layout == Layout::Partitions;
  if (s == Surface::HoleDark) return true;
  if (s == Surface::Paper) return layout != Layout::Partitions && layout != Layout::Bays;
  switch (layout) {
    case Layout::Partitions: return s < Surface::ConcreteFloor || s == Surface::ConcreteWall; // the slab, where the floor has a hole
    case Layout::Bays: return (s >= Surface::ConcreteFloor && s < Surface::PeelPaint) || s == Surface::Cloth || s == Surface::Gloss; // the last two are in and on its cars
    case Layout::Inn: return (s >= Surface::BellPaper && s <= Surface::Plate) || s == Surface::Books || s == Surface::Metal || s == Surface::Timber || s == Surface::KeyGlow || s == Surface::TubeLens || s == Surface::Stain;
    case Layout::School:
      switch (s) {
        case Surface::Timber: case Surface::TubeLens: case Surface::Stain: case Surface::Panelling: case Surface::Parquet: case Surface::Wood: case Surface::Plaster:
        case Surface::Cloth: case Surface::Gloss: case Surface::ShadeGlass: case Surface::Plate: return true;
        default: return s >= Surface::FloorTile && s <= Surface::WindowGlass;
      }
    case Layout::Mall:
      switch (s) {
        case Surface::ConcreteFloor: case Surface::ConcreteCeiling: case Surface::BlockWall: case Surface::Metal: case Surface::Timber: case Surface::TubeLens: case Surface::Stain:
        case Surface::WovenCarpet: case Surface::Panelling: case Surface::Parquet: case Surface::Wood: case Surface::Plaster: case Surface::Tile: case Surface::Cloth: case Surface::Gloss:
        case Surface::ShadeGlass: case Surface::FloorTile: case Surface::Louvre: case Surface::Books: case Surface::Ground: case Surface::WindowGlass: return true;
        default: return s >= Surface::Terrazzo && s <= Surface::Water;
      }
    case Layout::Suburb:
      switch (s) {
        case Surface::ConcreteWall: case Surface::Metal: case Surface::Timber: case Surface::TubeLens: case Surface::CarPaint: case Surface::CarGlass: case Surface::CarTrim: case Surface::Stain:
        case Surface::KeyGlow: case Surface::BrickWall: case Surface::BellPaper: case Surface::WovenCarpet: case Surface::Panelling: case Surface::Parquet: case Surface::Picture: case Surface::Wood:
        case Surface::Plaster: case Surface::Tile: case Surface::Cloth: case Surface::Gloss: case Surface::ShadeGlass: case Surface::Plate: case Surface::FloorTile: case Surface::Books:
        case Surface::Ground: case Surface::Foliage: return true;
        default: return s >= Surface::Siding && s <= Surface::Waysign;
      }
    case Layout::Pools:
      switch (s) {
        case Surface::TubeLens: case Surface::Wood: case Surface::Plaster: case Surface::Cloth: case Surface::Gloss: case Surface::ShadeGlass: case Surface::Plate:
        case Surface::Louvre: case Surface::WindowGlass: case Surface::Stain: return true;
        default: return s >= Surface::PoolTile && s <= Surface::Ripple;
      }
    case Layout::Court:
      switch (s) {
        case Surface::ConcreteFloor: case Surface::ConcreteWall: case Surface::ConcreteCeiling: case Surface::Metal: case Surface::Timber: case Surface::TubeLens: case Surface::Stain: case Surface::KeyGlow:
        case Surface::PeelPaint: case Surface::PipeWrap: case Surface::RustMetal: case Surface::WarmTube: case Surface::BellPaper: case Surface::WovenCarpet: case Surface::Panelling: case Surface::Parquet:
        case Surface::Picture: case Surface::Wood: case Surface::Plaster: case Surface::Tile: case Surface::Cloth: case Surface::Gloss: case Surface::ShadeGlass: case Surface::FloorTile:
        case Surface::Louvre: case Surface::Books: case Surface::WindowGlass: case Surface::Terrazzo: case Surface::Panels: case Surface::Moss: case Surface::SignBox: case Surface::Siding: case Surface::Shingle:
        case Surface::Paving: case Surface::Lawn: case Surface::Foliage: case Surface::Crown: case Surface::Bark: case Surface::Hedge: case Surface::Panes:
        // and what is only behind its windows
        case Surface::HoleDark: case Surface::Wallpaper: case Surface::Baseboard: case Surface::Carpet: case Surface::CeilingTile: case Surface::CeilingGrid: case Surface::TrofferLens:
        case Surface::Ground: case Surface::CarTrim: case Surface::Slab: case Surface::Damask: return true;
        default: return s >= Surface::MossBed && s <= Surface::Drape;
      }
    default: break;
  }
  switch (s) {
    case Surface::ConcreteFloor: case Surface::ConcreteCeiling: case Surface::Metal: case Surface::Timber: case Surface::TubeLens:
    case Surface::Stain: case Surface::CarTrim: case Surface::KeyGlow: case Surface::Wood: case Surface::Plaster: case Surface::Cloth: case Surface::Gloss: return true;
    default: return s >= Surface::PeelPaint && s <= Surface::WarmTube;
  }
}
Surface LensSurface(Layout layout) { return layout == Layout::Partitions ? Surface::TrofferLens : Surface::TubeLens; }
double LampHeight(const World& w, int region) {
  if (LevelOf(w).layout != Layout::Bays) return kCeil;
  return w.Region(region).home == "service" ? bays::kLampLow : bays::kLamp;
}

RegionBuild BuildRegion(const World& w, int region) {
  if (LevelOf(w).layout == Layout::Bays) return BuildBayRegion(w, region);
  RegionBuild out;
  out.region = region;
  const RegionState& reg = w.Region(region);
  out.version = reg.version;
  const RegionContent& c = reg.content;
  out.movingWall = reg.hasMotion ? reg.motion.wall : -1;

  const double own = OwnSkin(reg);
  for (int k = 0; k < static_cast<int>(c.walls.size()); ++k)
    WallPiece(k == out.movingWall ? out.moving : out.main, c.walls[static_cast<size_t>(k)], own);
  for (const Passage& ps : c.passages)
    for (const Wall& wl : PassageWalls(ps)) WallPiece(out.main, wl, own);
  for (const ArchWall& a : c.archWalls) ArchPiece(out.main, a, own);
  for (const Pillar& pl : c.pillars) PillarPiece(out.main, pl);

  // floor: the carpet runs on across region seams (world-aligned UVs everywhere)
  std::vector<Rect> holes;
  for (const Hole& h : c.holes) holes.push_back(h.r);
  Writer carpet = W(out.main, Surface::Carpet);
  for (const Rect& r : FloorPieces(reg.rect, holes)) {
    carpet.Up(r.x0, r.z0, r.x1, r.z1, 0);
    Collide(out.main, r, -kFloorDepth, 0);
  }
  for (const Rect& h : holes) HolePiece(out.main, h);

  // ceiling and troffers
  const std::vector<Fixture> all = AllFixtures(c);
  std::vector<Rect> troffers;
  for (const Fixture& f : all) troffers.push_back(FixtureRect(f));
  CeilingPiece(out.main, reg.rect, troffers, CeilingThings(reg.rect, troffers, c));
  Sockets(out.main, reg.rect, c, out.movingWall, own);
  Collide(out.main, reg.rect, kCeil, kCeil + kCeilSlab);
  for (int k = 0; k < static_cast<int>(all.size()); ++k) TrofferPiece(out.main, all[static_cast<size_t>(k)], k, out.lenses);

  std::vector<float> bright;
  for (const Fixture& f : all) bright.push_back(f.off ? 0.f : static_cast<float>(std::min(1.0, f.intensity)));
  SetLensBrightness(out.main.surf[static_cast<int>(Surface::TrofferLens)], out.lenses, bright);
  Settle(out.main);
  return out;
}

Piece BuildEdge(const World& w, int region, int side) {
  if (LevelOf(w).layout == Layout::Bays) return BuildBayEdge(w, region, side);
  Piece p;
  const int owner = EdgeOwner(w, region, side);
  if (owner < 0) return p;
  for (const Wall& wl : EdgeWalls(w, region, side)) WallPiece(p, wl, OwnSkin(w.Region(owner)));
  Settle(p);
  return p;
}

Piece BuildShell(const World& w) {
  if (LevelOf(w).layout == Layout::Bays) return BuildBayShell(w);
  Piece p;
  if (!HasSeam(w)) {
    for (const Solid& s : w.ShellSolids()) SolidBlock(p, RectOf(s), nullptr);
    return p;
  }
  const SeamLine line = SeamOf(w);
  for (const Solid& s : w.ShellSolids()) {
    Rect r = RectOf(s);
    // the wall the corridor goes through, in two parts
    if (line.dx != 0 ? s.x0 == s.x1 && s.x0 == line.x : s.z0 == s.z1 && s.z0 == line.z) {
      Rect q = r;
      if (line.dx != 0) { r.z1 = line.z - seam::kHalf; q.z0 = line.z + seam::kHalf; }
      else { r.x1 = line.x - seam::kHalf; q.x0 = line.x + seam::kHalf; }
      SolidBlock(p, q, nullptr);
    }
    SolidBlock(p, r, nullptr);
  }
  Settle(p);
  return p;
}

SeamBuild BuildSeam(const World& w) {
  SeamBuild out;
  if (!HasSeam(w)) return out;
  const SeamLine line = SeamOf(w);
  constexpr double half = seam::kHalf, last = seam::kLong - seam::kBare;
  // `in` along it, `across` to the right
  const auto P = [&](double in, double across, double y) { return V3{line.x + line.dx * in - line.dz * across, y, line.z + line.dz * in + line.dx * across}; };
  const auto R = [&](double in0, double a0, double in1, double a1) {
    const V3 p = P(in0, a0, 0), q = P(in1, a1, 0);
    return Rect{std::min(p.x, q.x), std::min(p.z, q.z), std::max(p.x, q.x), std::max(p.z, q.z)};
  };
  Piece& m = out.main;
  // the walls start inside the outer wall and end one after the other
  constexpr double t = kWallT;
  SolidBlock(m, R(t / 2, -half - t, last + 0.9, -half), nullptr);
  SolidBlock(m, R(t / 2, half, last, half + t), nullptr);
  // lamps a little farther apart than anywhere else, and the last of them dead
  for (double in : {2.4, 6.6, 11.4}) {
    const V3 c = P(in, 0, 0);
    Fixture f;
    f.x = c.x; f.z = c.z; f.alongX = line.dx != 0;
    f.warmth = 0.5 - in * 0.04;
    f.intensity = in > 11 ? 0.55 : 1;
    out.lamps.push_back(f);
  }
  std::vector<Rect> troffers;
  for (const Fixture& f : out.lamps) troffers.push_back(FixtureRect(f));
  CeilingPiece(m, R(0, -half, last - 0.5, half), troffers);
  std::vector<LensRef> lenses;
  for (size_t k = 0; k < out.lamps.size(); ++k) TrofferPiece(m, out.lamps[k], static_cast<int>(k), lenses);
  std::vector<float> bright;
  for (const Fixture& f : out.lamps) bright.push_back(static_cast<float>(f.intensity));
  SetLensBrightness(m.surf[static_cast<int>(Surface::TrofferLens)], lenses, bright);

  // the carpet: from Level 0's brown to the blue of what comes after
  Writer pile = W(m, Surface::PileCarpet);
  constexpr double brown[3] = {0.51, 0.38, 0.20}, blue[3] = {0.25, 0.47, 1.0}; // over the pile's own colour
  const auto Dye = [&](double in) {
    const double k = SeamBlue(in);
    pile.r = static_cast<float>(brown[0] + (blue[0] - brown[0]) * k);
    pile.g = static_cast<float>(brown[1] + (blue[1] - brown[1]) * k);
    pile.bl = static_cast<float>(brown[2] + (blue[2] - brown[2]) * k);
  };
  const V3 up{0, 1, 0};
  constexpr int steps = 20;
  for (int k = 0; k < steps; ++k) {
    const double a = seam::kLong * k / steps, b = seam::kLong * (k + 1) / steps;
    const V3 q[4] = {P(a, -half, 0), P(b, -half, 0), P(b, half, 0), P(a, half, 0)};
    for (int c = 0; c < 4; ++c) { Dye(c == 1 || c == 2 ? b : a); pile.Vert(q[c], up); }
    pile.Close(q[0], q[1], q[2], up);
  }
  // its bare end hangs over nothing: the slab under it, seen from nowhere but the end
  const Rect floor = R(0, -half - t, seam::kLong, half + t);
  Collide(m, floor, -0.5, 0);
  Collide(m, R(seam::kLong, -half - t, seam::kLong + 0.3, half + t), 0, kCeil);
  Collide(m, R(last, half, seam::kLong, half + t), 0, kCeil);
  Collide(m, R(last + 0.9, -half - t, seam::kLong, -half), 0, kCeil);
  Collide(m, R(0, -half, seam::kLong, half), kCeil, kCeil + 0.2);

  // and round it the mist: a box of it, seen from inside
  Writer mist{out.mist, 1.0};
  constexpr double wide = 7, near = last - 0.6, far = seam::kLong + 6;
  const V3 to = V3{line.dx, 0, line.dz}, right = V3{-line.dz, 0, line.dx};
  const V3 back{-to.x, 0, -to.z}, left{-right.x, 0, -right.z};
  mist.Quad(P(far, -wide, -wide), P(far, wide, -wide), P(far, wide, wide), P(far, -wide, wide), back);
  mist.Quad(P(near, -wide, -wide), P(far, -wide, -wide), P(far, -wide, wide), P(near, -wide, wide), right);
  mist.Quad(P(near, wide, -wide), P(far, wide, -wide), P(far, wide, wide), P(near, wide, wide), left);
  mist.Quad(P(near, -wide, wide), P(far, -wide, wide), P(far, wide, wide), P(near, wide, wide), {0, -1, 0});
  mist.Quad(P(near, -wide, -wide), P(far, -wide, -wide), P(far, wide, -wide), P(near, wide, -wide), up);
  // its near side, round the corridor: seen between the end of one wall and of the other
  const double lo = half + t, hi = kCeil;
  mist.Quad(P(near, -wide, -wide), P(near, -lo, -wide), P(near, -lo, wide), P(near, -wide, wide), to);
  mist.Quad(P(near, lo, -wide), P(near, wide, -wide), P(near, wide, wide), P(near, lo, wide), to);
  mist.Quad(P(near, -lo, hi), P(near, lo, hi), P(near, lo, wide), P(near, -lo, wide), to);
  Settle(m);
  return out;
}

void SetLensBrightness(Buffer& lens, const std::vector<LensRef>& refs, const std::vector<float>& brightness) {
  for (const LensRef& r : refs) {
    if (r.fixture < 0 || static_cast<size_t>(r.fixture) >= brightness.size()) continue;
    const float v = std::max(0.f, std::min(1.f, brightness[static_cast<size_t>(r.fixture)]));
    for (uint32_t k = r.first; k < r.first + r.count && (k + 1) * 4 <= lens.col.size(); ++k) lens.col[k * 4] = v;
  }
}

Buffer EngineFrame(const Buffer& b) {
  Buffer o = b;
  constexpr float cm = 100.f;
  for (size_t k = 0; k + 2 < o.pos.size(); k += 3) {
    o.pos[k] = b.pos[k] * cm; o.pos[k + 1] = b.pos[k + 2] * cm; o.pos[k + 2] = b.pos[k + 1] * cm;
    o.nrm[k] = b.nrm[k]; o.nrm[k + 1] = b.nrm[k + 2]; o.nrm[k + 2] = b.nrm[k + 1];
  }
  for (size_t k = 0; k + 2 < o.way.size(); k += 3) std::swap(o.way[k + 1], o.way[k + 2]);
  for (size_t t = 0; t + 2 < o.idx.size(); t += 3) std::swap(o.idx[t + 1], o.idx[t + 2]);
  return o;
}

std::vector<float> Tangents(const Buffer& b) {
  const size_t n = b.Verts();
  std::vector<double> u(n * 3, 0.0), v(n * 3, 0.0);
  for (size_t t = 0; t + 2 < b.idx.size(); t += 3) {
    const size_t i = b.idx[t], j = b.idx[t + 1], k = b.idx[t + 2];
    double e[3], f[3];
    for (size_t c = 0; c < 3; ++c) { e[c] = static_cast<double>(b.pos[j * 3 + c]) - b.pos[i * 3 + c]; f[c] = static_cast<double>(b.pos[k * 3 + c]) - b.pos[i * 3 + c]; }
    const double u1 = static_cast<double>(b.uv0[j * 2]) - b.uv0[i * 2], v1 = static_cast<double>(b.uv0[j * 2 + 1]) - b.uv0[i * 2 + 1];
    const double u2 = static_cast<double>(b.uv0[k * 2]) - b.uv0[i * 2], v2 = static_cast<double>(b.uv0[k * 2 + 1]) - b.uv0[i * 2 + 1];
    const double turn = u1 * v2 - u2 * v1;
    if (std::fabs(turn) < 1e-14) continue; // a single point of the picture drawn out: no direction in it
    const double s = turn > 0 ? 1 : -1; // not divided by it: large triangles count for more
    for (size_t c = 0; c < 3; ++c) {
      const double du = (e[c] * v2 - f[c] * v1) * s, dv = (f[c] * u1 - e[c] * u2) * s;
      for (const size_t q : {i, j, k}) { u[q * 3 + c] += du; v[q * 3 + c] += dv; }
    }
  }
  std::vector<float> out(n * 4);
  for (size_t k = 0; k < n; ++k) {
    const double m[3] = {b.nrm[k * 3], b.nrm[k * 3 + 1], b.nrm[k * 3 + 2]};
    double t[3] = {u[k * 3], u[k * 3 + 1], u[k * 3 + 2]};
    const auto square = [&] {
      const double off = t[0] * m[0] + t[1] * m[1] + t[2] * m[2];
      for (size_t c = 0; c < 3; ++c) t[c] -= m[c] * off;
      return std::sqrt(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]);
    };
    const double whole = std::sqrt(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]);
    double l = square();
    if (!(l > 1e-6 * whole) || whole <= 0) { // nothing to go by: any direction in the surface
      const bool upright = std::fabs(m[2]) > .9;
      t[0] = upright ? 1 : 0; t[1] = 0; t[2] = upright ? 0 : 1;
      l = square();
    }
    if (l <= 0) l = 1;
    for (double& c : t) c /= l;
    l = square(); // once more: little may have been left of it, and the normal is only as exact as a float
    for (size_t c = 0; c < 3; ++c) out[k * 4 + c] = static_cast<float>(t[c] / l);
    const double* w = &v[k * 3];
    const double side = (m[1] * t[2] - m[2] * t[1]) * w[0] + (m[2] * t[0] - m[0] * t[2]) * w[1] + (m[0] * t[1] - m[1] * t[0]) * w[2];
    out[k * 4 + 3] = side < 0 ? -1.f : 1.f;
  }
  return out;
}

void NearUv(Buffer& b) {
  const size_t n = b.Verts();
  // corners that share a triangle belong together
  std::vector<uint32_t> up(n);
  for (size_t k = 0; k < n; ++k) up[k] = static_cast<uint32_t>(k);
  const auto Top = [&](uint32_t k) { while (up[k] != k) k = up[k] = up[up[k]]; return k; };
  for (size_t t = 0; t + 2 < b.idx.size(); t += 3) for (size_t c = 1; c < 3; ++c) up[Top(b.idx[t + c])] = Top(b.idx[t]);
  struct Reach { float lo[4] = {1e9f, 1e9f, 1e9f, 1e9f}, hi[4] = {-1e9f, -1e9f, -1e9f, -1e9f}; };
  std::vector<Reach> of(n);
  const auto At = [&](size_t k, size_t c) -> float& { return c < 2 ? b.uv0[k * 2 + c] : b.uv1[k * 2 + c - 2]; };
  for (size_t k = 0; k < n; ++k) {
    Reach& r = of[Top(static_cast<uint32_t>(k))];
    for (size_t c = 0; c < 4; ++c) { r.lo[c] = std::min(r.lo[c], At(k, c)); r.hi[c] = std::max(r.hi[c], At(k, c)); }
  }
  for (size_t k = 0; k < n; ++k) {
    const Reach& r = of[Top(static_cast<uint32_t>(k))];
    for (size_t c = 0; c < 4; ++c) {
      const double mid = (static_cast<double>(r.lo[c]) + r.hi[c]) / 2, step = c < 2 ? 1 : kMacroSteps;
      At(k, c) = static_cast<float>(At(k, c) - step * (c < 2 ? std::floor(mid) : std::floor(mid / step + .5)));
    }
  }
}

void CutUv(Buffer& b) {
  constexpr float kLength = 10;
  float lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f};
  for (size_t k = 0; k < b.uv0.size(); ++k) { lo[k & 1] = std::min(lo[k & 1], b.uv0[k]); hi[k & 1] = std::max(hi[k & 1], b.uv0[k]); }
  if (hi[0] - lo[0] <= kLength && hi[1] - lo[1] <= kLength) return;
  // each corner once for every length it is used in
  std::map<std::array<int64_t, 3>, uint32_t> own;
  std::vector<uint8_t> used(b.Verts(), 0);
  const bool lit = b.sun.size() == b.Verts() * 4, led = b.way.size() == b.Verts() * 3;
  for (size_t t = 0; t + 2 < b.idx.size(); t += 3) {
    int64_t in[2];
    for (size_t c = 0; c < 2; ++c) in[c] = static_cast<int64_t>(std::floor((b.uv0[b.idx[t] * 2 + c] + b.uv0[b.idx[t + 1] * 2 + c] + b.uv0[b.idx[t + 2] * 2 + c]) / 3 / kLength));
    for (size_t k = 0; k < 3; ++k) {
      const uint32_t v = b.idx[t + k];
      const auto made = own.insert({{static_cast<int64_t>(v), in[0], in[1]}, v});
      if (made.second && used[v]) {
        made.first->second = static_cast<uint32_t>(b.Verts());
        for (size_t c = 0; c < 3; ++c) { b.pos.push_back(b.pos[v * 3 + c]); b.nrm.push_back(b.nrm[v * 3 + c]); if (led) b.way.push_back(b.way[v * 3 + c]); }
        for (size_t c = 0; c < 2; ++c) { b.uv0.push_back(b.uv0[v * 2 + c]); b.uv1.push_back(b.uv1[v * 2 + c]); }
        for (size_t c = 0; c < 4; ++c) { b.col.push_back(b.col[v * 4 + c]); if (lit) b.sun.push_back(b.sun[v * 4 + c]); }
      }
      if (made.second && !used[v]) used[v] = 1;
      b.idx[t + k] = made.first->second;
    }
  }
}

namespace { constexpr double kHeads[] = {2.55, 2.75, 3.55, 4.25, 5.25}; } // the heights windows end at (school::HeadOf)
bool Sunlit(Surface s) {
  switch (s) {
    case Surface::Timber: case Surface::Panelling: case Surface::Parquet: case Surface::Wood: case Surface::Plaster: case Surface::Cloth: case Surface::Gloss: case Surface::Plate:
    case Surface::FloorTile: case Surface::Louvre: case Surface::Books: case Surface::Ground: case Surface::Chalk: case Surface::WindowGlass: return true;
    case Surface::PoolTile: case Surface::Mosaic: case Surface::Ripple: case Surface::Paper: case Surface::Bark: case Surface::Crown: case Surface::Foliage: return true;
    default: return false;
  }
}
double SunCode(int count, double head) {
  int k = 0;
  for (int i = 1; i < 5; ++i) if (std::abs(kHeads[i] - head) < std::abs(kHeads[k] - head)) k = i;
  return count + .1 * k + .05;
}
void SunDecode(double code, int& count, double& head) {
  count = static_cast<int>(code);
  head = kHeads[std::clamp(static_cast<int>((code - count) * 10), 0, 4)];
}

void EngineBox(const Box& b, double centre[3], double half[3]) {
  constexpr double cm = 100.0;
  centre[0] = (b.x0 + b.x1) / 2 * cm; centre[1] = (b.z0 + b.z1) / 2 * cm; centre[2] = (b.y0 + b.y1) / 2 * cm;
  half[0] = (b.x1 - b.x0) / 2 * cm;   half[1] = (b.z1 - b.z0) / 2 * cm;   half[2] = (b.y1 - b.y0) / 2 * cm;
}

} // namespace mesh
} // namespace yr
