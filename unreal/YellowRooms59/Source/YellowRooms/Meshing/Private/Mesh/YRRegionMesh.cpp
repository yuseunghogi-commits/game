#include "Mesh/YRRegionMesh.h"

#include "Core/YRGeom.h"
#include "Core/YRPassage.h"

#include <algorithm>
#include <cmath>

namespace yr {
namespace mesh {

namespace {

constexpr double kBaseH = 0.10;     // baseboard height
constexpr double kBaseT = 0.012;    // baseboard projection from the wall face
constexpr double kTeeW = 0.024;     // exposed grid tee width
constexpr double kTeeD = 0.008;     // tee drop below the tile face
constexpr double kFrameW = 0.03;    // troffer frame width
constexpr double kFrameD = 0.016;   // frame drop below the tile face (covers the tees under it)
constexpr double kLensUp = 0.010;   // lens recess: kCeil - kLensUp is below the tile, above the frame
constexpr int kArchSeg = 16;        // soffit segments per arch
constexpr int kArchBoxes = 8;       // stepped collision boxes per arch spandrel

struct V3 { double x, y, z; };
V3 Sub(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 Cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
double Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 Norm(V3 a) { const double l = std::sqrt(Dot(a, a)); return l > 0 ? V3{a.x / l, a.y / l, a.z / l} : a; }

/** Small deterministic hash -> [0, 1). */
double Hash01(double a, double b, uint32_t salt) {
  uint32_t h = salt * 0x9E3779B9u;
  h ^= static_cast<uint32_t>(static_cast<int64_t>(std::floor(a * 64.0))) * 0x85EBCA6Bu;
  h = (h << 13) | (h >> 19);
  h ^= static_cast<uint32_t>(static_cast<int64_t>(std::floor(b * 64.0))) * 0xC2B2AE35u;
  h ^= h >> 16; h *= 0x7FEB352Du; h ^= h >> 15; h *= 0x846CA68Bu; h ^= h >> 16;
  return (h & 0xFFFFFF) / 16777216.0;
}

/** Appends geometry to one buffer: world-aligned UVs, one colour per call site. */
struct Writer {
  Buffer& b;
  double repeat;
  float r = 1, g = 1, bl = 1, a = 1;

  void Uv(V3 p, V3 n, double& u, double& v) const {
    // floors and ceilings: plan (x, z); walls: (along, -height), so the texture's top is up
    if (std::abs(n.y) > 0.5) { u = p.x; v = p.z; }
    else if (std::abs(n.x) > std::abs(n.z)) { u = p.z; v = -p.y; }
    else { u = p.x; v = -p.y; }
  }
  void Vert(V3 p, V3 n) {
    double u, v;
    Uv(p, n, u, v);
    b.pos.insert(b.pos.end(), {static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z)});
    b.nrm.insert(b.nrm.end(), {static_cast<float>(n.x), static_cast<float>(n.y), static_cast<float>(n.z)});
    b.uv0.insert(b.uv0.end(), {static_cast<float>(u / repeat), static_cast<float>(v / repeat)});
    b.uv1.insert(b.uv1.end(), {static_cast<float>(u / kMacroRepeat), static_cast<float>(v / kMacroRepeat)});
    b.col.insert(b.col.end(), {r, g, bl, a});
  }
  /** Quad p0..p3 (either winding) facing n: front face where (B-A)x(C-A) points along n. */
  void Quad(V3 p0, V3 p1, V3 p2, V3 p3, V3 n) {
    const uint32_t base = static_cast<uint32_t>(b.Verts());
    for (V3 p : {p0, p1, p2, p3}) Vert(p, n);
    const bool flip = Dot(Cross(Sub(p1, p0), Sub(p2, p0)), n) < 0;
    if (!flip) b.idx.insert(b.idx.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    else b.idx.insert(b.idx.end(), {base, base + 2, base + 1, base, base + 3, base + 2});
  }
  /** Axis-aligned box (x, y, z ranges); top and bottom faces optional. */
  void BoxFaces(double x0, double y0, double z0, double x1, double y1, double z1, bool top, bool bottom) {
    const V3 A{x0, y0, z0}, B{x1, y0, z0}, C{x1, y0, z1}, D{x0, y0, z1};
    const V3 E{x0, y1, z0}, F{x1, y1, z0}, G{x1, y1, z1}, H{x0, y1, z1};
    Quad(A, B, F, E, {0, 0, -1});
    Quad(C, D, H, G, {0, 0, 1});
    Quad(D, A, E, H, {-1, 0, 0});
    Quad(B, C, G, F, {1, 0, 0});
    if (top) Quad(E, F, G, H, {0, 1, 0});
    if (bottom) Quad(A, D, C, B, {0, -1, 0});
  }
  void Down(double x0, double z0, double x1, double z1, double y) { Quad({x0, y, z0}, {x1, y, z0}, {x1, y, z1}, {x0, y, z1}, {0, -1, 0}); }
  void Up(double x0, double z0, double x1, double z1, double y) { Quad({x0, y, z0}, {x1, y, z0}, {x1, y, z1}, {x0, y, z1}, {0, 1, 0}); }
};

Writer W(Piece& p, Surface s) { return Writer{p.surf[static_cast<int>(s)], RepeatMetres(s)}; }

void Collide(Piece& p, const Rect& r, double y0, double y1) { p.collision.push_back({r.x0, y0, r.z0, r.x1, y1, r.z1}); }

/** A wallpaper tint per wall: +-3 % value, a little warmer or cooler. Restrained imperfection. */
void Tint(Writer& w, const Rect& r) {
  const double h = Hash01(r.x0 + r.x1, r.z0 + r.z1, 7u);
  const float v = static_cast<float>(0.97 + 0.06 * h);
  const float warm = static_cast<float>(0.01 * (Hash01(r.z0, r.x0, 11u) - 0.5));
  w.r = v + warm; w.g = v; w.bl = v - warm;
}

/** A straight solid (wall or pier) full height, its baseboard, and its collision box. */
void SolidBlock(Piece& p, const Rect& r, bool tinted = true) {
  Writer wall = W(p, Surface::Wallpaper);
  if (tinted) Tint(wall, r);
  wall.BoxFaces(r.x0, 0, r.z0, r.x1, kCeil, r.z1, false, false);
  Writer base = W(p, Surface::Baseboard);
  base.BoxFaces(r.x0 - kBaseT, 0, r.z0 - kBaseT, r.x1 + kBaseT, kBaseH, r.z1 + kBaseT, true, false);
  Collide(p, r, 0, kCeil);
}

void WallPiece(Piece& p, const Wall& w) { SolidBlock(p, RectOf(WallSolid(w, -1))); }

/** An arch wall: piers as blocks; above each opening two spandrel faces and a curved soffit. */
void ArchPiece(Piece& p, const ArchWall& a) {
  std::vector<Rect> piers;
  BlockRects(ArchSolid(a, -1), piers);
  for (const Rect& r : piers)
    if (r.W() > 1e-3 && r.D() > 1e-3) SolidBlock(p, r);
  const double h = a.t / 2;
  auto At = [&](double s, double off, double y) { return a.alongX ? V3{s, y, a.at + off} : V3{a.at + off, y, s}; };
  const V3 nPlus = a.alongX ? V3{0, 0, 1} : V3{1, 0, 0};
  Writer wall = W(p, Surface::Wallpaper);
  for (const Arch& ar : a.arches) {
    const double R = ar.w / 2;
    auto Hgt = [&](double u) { const double d = u - ar.c; return std::min(kCeil, ar.spring + std::sqrt(std::max(0.0, R * R - d * d))); };
    for (int k = 0; k < kArchSeg; ++k) {
      const double u0 = ar.c - R + ar.w * k / kArchSeg, u1 = ar.c - R + ar.w * (k + 1) / kArchSeg;
      const double h0 = Hgt(u0), h1 = Hgt(u1);
      for (double side : {-h, h}) {
        const V3 n = side > 0 ? nPlus : V3{-nPlus.x, -nPlus.y, -nPlus.z};
        if (kCeil - std::min(h0, h1) > 1e-4) wall.Quad(At(u0, side, h0), At(u1, side, h1), At(u1, side, kCeil), At(u0, side, kCeil), n);
      }
      const double dx = ((u0 + u1) / 2 - ar.c) / R;
      const V3 n = Norm(a.alongX ? V3{-dx, -std::sqrt(std::max(0.0, 1 - dx * dx)), 0} : V3{0, -std::sqrt(std::max(0.0, 1 - dx * dx)), -dx});
      if (kCeil - std::max(h0, h1) > 1e-4 || kCeil - std::min(h0, h1) > 1e-4) wall.Quad(At(u0, -h, h0), At(u1, -h, h1), At(u1, h, h1), At(u0, h, h0), n);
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

void PillarPiece(Piece& p, const Pillar& pl) { SolidBlock(p, RectOf(PillarSolid(pl, -1)), false); }

std::vector<Rect> FloorPieces(const Rect& r, const std::vector<Rect>& holes) {
  std::vector<Rect> out{r};
  for (const Rect& h : holes) {
    std::vector<Rect> next;
    for (const Rect& a : out) {
      if (!Overlaps(a, h)) { next.push_back(a); continue; }
      if (h.z0 > a.z0) next.push_back({a.x0, a.z0, a.x1, std::min(a.z1, h.z0)});
      if (h.z1 < a.z1) next.push_back({a.x0, std::max(a.z0, h.z1), a.x1, a.z1});
      const double z0 = std::max(a.z0, h.z0), z1 = std::min(a.z1, h.z1);
      if (h.x0 > a.x0) next.push_back({a.x0, z0, std::min(a.x1, h.x0), z1});
      if (h.x1 < a.x1) next.push_back({std::max(a.x0, h.x1), z0, a.x1, z1});
    }
    out.clear();
    for (const Rect& a : next) if (a.W() > 1e-6 && a.D() > 1e-6) out.push_back(a);
  }
  return out;
}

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
void CeilingPiece(Piece& p, const Rect& rect, const std::vector<Rect>& troffers) {
  Writer tile = W(p, Surface::CeilingTile);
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
      // passage troffers sit on their own grid: cut every troffer footprint out of the tile
      for (const Rect& q : FloorPieces({x0, z0, x1, z1}, troffers)) tile.Down(q.x0, q.z0, q.x1, q.z1, kCeil);
    }
  Writer tee = W(p, Surface::CeilingGrid);
  const double hw = kTeeW / 2, y = kCeil - kTeeD;
  auto Strip = [&](bool alongX, double line, double a, double b) {
    if (b - a < 1e-4) return;
    if (alongX) {
      tee.Down(a, line - hw, b, line + hw, y);
      tee.Quad({a, y, line - hw}, {b, y, line - hw}, {b, kCeil, line - hw}, {a, kCeil, line - hw}, {0, 0, -1});
      tee.Quad({a, y, line + hw}, {b, y, line + hw}, {b, kCeil, line + hw}, {a, kCeil, line + hw}, {0, 0, 1});
    } else {
      tee.Down(line - hw, a, line + hw, b, y);
      tee.Quad({line - hw, y, a}, {line - hw, y, b}, {line - hw, kCeil, b}, {line - hw, kCeil, a}, {-1, 0, 0});
      tee.Quad({line + hw, y, a}, {line + hw, y, b}, {line + hw, kCeil, b}, {line + hw, kCeil, a}, {1, 0, 0});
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
    frame.BoxFaces(x0, y, z0, x1, kCeil, z1, false, true);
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
  Writer dark = W(p, Surface::HoleDark);
  const double d = -kHoleDepth;
  dark.Up(h.x0, h.z0, h.x1, h.z1, d);
  dark.Quad({h.x0, d, h.z0}, {h.x1, d, h.z0}, {h.x1, 0, h.z0}, {h.x0, 0, h.z0}, {0, 0, 1});
  dark.Quad({h.x0, d, h.z1}, {h.x1, d, h.z1}, {h.x1, 0, h.z1}, {h.x0, 0, h.z1}, {0, 0, -1});
  dark.Quad({h.x0, d, h.z0}, {h.x0, d, h.z1}, {h.x0, 0, h.z1}, {h.x0, 0, h.z0}, {1, 0, 0});
  dark.Quad({h.x1, d, h.z0}, {h.x1, d, h.z1}, {h.x1, 0, h.z1}, {h.x1, 0, h.z0}, {-1, 0, 0});
  // an invisible lid below the rim: the player steps down into the hole, not through the world
  Collide(p, h, kLidBottom, kLidTop);
}

} // namespace

void Buffer::Clear() { pos.clear(); nrm.clear(); uv0.clear(); uv1.clear(); col.clear(); idx.clear(); }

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
    default: return "?";
  }
}

double RepeatMetres(Surface s) {
  switch (s) {
    case Surface::Wallpaper: return 1.0; // Tools/AssetGen: 1024 px per repeat
    case Surface::Carpet: return 0.8;
    case Surface::CeilingTile: return kTile;
    default: return 1.0;
  }
}

RegionBuild BuildRegion(const World& w, int region) {
  RegionBuild out;
  out.region = region;
  const RegionState& reg = w.Region(region);
  out.version = reg.version;
  const RegionContent& c = reg.content;
  out.movingWall = reg.hasMotion ? reg.motion.wall : -1;

  for (int k = 0; k < static_cast<int>(c.walls.size()); ++k)
    WallPiece(k == out.movingWall ? out.moving : out.main, c.walls[static_cast<size_t>(k)]);
  for (const Passage& ps : c.passages)
    for (const Wall& wl : PassageWalls(ps)) WallPiece(out.main, wl);
  for (const ArchWall& a : c.archWalls) ArchPiece(out.main, a);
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
  CeilingPiece(out.main, reg.rect, troffers);
  Collide(out.main, reg.rect, kCeil, kCeil + kCeilSlab);
  for (int k = 0; k < static_cast<int>(all.size()); ++k) TrofferPiece(out.main, all[static_cast<size_t>(k)], k, out.lenses);

  std::vector<float> bright;
  for (const Fixture& f : all) bright.push_back(f.off ? 0.f : static_cast<float>(std::min(1.0, f.intensity)));
  SetLensBrightness(out.main.surf[static_cast<int>(Surface::TrofferLens)], out.lenses, bright);
  return out;
}

Piece BuildEdge(const World& w, int region, int side) {
  Piece p;
  for (const Wall& wl : EdgeWalls(w, region, side)) WallPiece(p, wl);
  return p;
}

Piece BuildShell(const World& w) {
  Piece p;
  for (const Solid& s : w.ShellSolids()) SolidBlock(p, RectOf(s), false);
  return p;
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
  for (size_t t = 0; t + 2 < o.idx.size(); t += 3) std::swap(o.idx[t + 1], o.idx[t + 2]);
  return o;
}

void EngineBox(const Box& b, double centre[3], double half[3]) {
  constexpr double cm = 100.0;
  centre[0] = (b.x0 + b.x1) / 2 * cm; centre[1] = (b.z0 + b.z1) / 2 * cm; centre[2] = (b.y0 + b.y1) / 2 * cm;
  half[0] = (b.x1 - b.x0) / 2 * cm;   half[1] = (b.z1 - b.z0) / 2 * cm;   half[2] = (b.y1 - b.y0) / 2 * cm;
}

} // namespace mesh
} // namespace yr
