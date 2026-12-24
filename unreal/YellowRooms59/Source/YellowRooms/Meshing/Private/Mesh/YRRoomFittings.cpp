// What Level 0's ceiling carries besides its lamps, what is let into its walls, and what a hole in its floor is cut out of.
// Everything here depends on where the walls stand and on nothing else, so that a region drawn again looks the same.
#include "YRPlanMeshParts.h"

#include <utility>

namespace yr {
namespace mesh {
namespace parts {

namespace {

constexpr Tint kPaint{.95f, .93f, .86f};  // white enamel, gone a little yellow
constexpr Tint kChrome{.56f, .55f, .52f};

/** Its place in the grid of the ceiling. */
Rect Cell(int i, int k) { return {i * kTile, k * kTile, (i + 1) * kTile, (k + 1) * kTile}; }

struct Room {
  const Rect& rect;
  const std::vector<Rect>& lamps;
  std::vector<Rect> walls;
  bool Bare(const Rect& q, double by) const {
    if (q.x0 < rect.x0 + .3 || q.z0 < rect.z0 + .3 || q.x1 > rect.x1 - .3 || q.z1 > rect.z1 - .3) return false; // whose wall stands on the border, one cannot tell from here
    for (const Rect& w : walls) if (Overlaps(q, Grow(w, by))) return false;
    for (const Rect& l : lamps) if (Overlaps(q, Grow(l, -.01))) return false;
    return true;
  }
};

/** A square outlet that throws the air four ways: blades one inside the other, and the dark of the duct behind them. */
void Outlet(Piece& p, double x, double z) {
  Writer f = W(p, Surface::TrofferHousing);
  Paint(f, kPaint);
  const auto At = [&](double u, double y, double v) { return V3{x + u, kCeil + y, z + v}; };
  constexpr double half = kTile / 2, neck = .262, up = .040;
  Writer d = W(p, Surface::HoleDark);
  d.Down(x - neck, z - neck, x + neck, z + neck, kCeil + up + .012);
  // four sides, each the first one turned
  for (int q = 0; q < 4; ++q) {
    const double c = q == 0 ? 1 : q == 2 ? -1 : 0, s = q == 1 ? 1 : q == 3 ? -1 : 0;
    const auto T = [&](double u, double y, double v) { return At(c * u - s * v, y, s * u + c * v); };
    const V3 in = {-c, 0, -s};
    f.Quad(T(half, .001, -half), T(half, .001, half), T(neck, .001, neck), T(neck, .001, -neck), {0, -1, 0});
    f.Quad(T(neck, .001, -neck), T(neck, .001, neck), T(neck, up + .012, neck), T(neck, up + .012, -neck), in);
    for (int k = 0; k < 4; ++k) {
      const double low = neck - .010 - k * .058, high = low - .034;
      const V3 blade[4] = {T(low, -.005, -low), T(low, -.005, low), T(high, up, high), T(high, up, -high)};
      Sheet(f, blade);
      f.Quad(T(low, -.005, -low), T(low, -.005, low), T(low - .0016, -.005, low - .0016), T(low - .0016, -.005, -low + .0016), {0, -1, 0}); // its rolled edge
    }
  }
  f.Down(x - .026, z - .026, x + .026, z + .026, kCeil - .004);
}

/** One that takes the air back: slanting blades across a frame. */
void Intake(Piece& p, double x, double z, bool alongX) {
  Writer f = W(p, Surface::TrofferHousing);
  Paint(f, kPaint, .97);
  constexpr double half = kTile / 2, open = .270, up = .026;
  Writer d = W(p, Surface::HoleDark);
  d.Down(x - open, z - open, x + open, z + open, kCeil + up + .016);
  const auto T = [&](double u, double y, double v) { return alongX ? V3{x + u, kCeil + y, z + v} : V3{x + v, kCeil + y, z + u}; };
  const auto N = [&](double u, double v) { return alongX ? V3{u, 0, v} : V3{v, 0, u}; };
  for (double e : {-1.0, 1.0}) {
    f.Quad(T(-half, .001, e * half), T(half, .001, e * half), T(open, .001, e * open), T(-open, .001, e * open), {0, -1, 0});
    f.Quad(T(e * half, .001, -half), T(e * half, .001, half), T(e * open, .001, open), T(e * open, .001, -open), {0, -1, 0});
    f.Quad(T(-open, .001, e * open), T(open, .001, e * open), T(open, up + .016, e * open), T(-open, up + .016, e * open), N(0, -e));
    f.Quad(T(e * open, .001, -open), T(e * open, .001, open), T(e * open, up + .016, open), T(e * open, up + .016, -open), N(-e, 0));
  }
  constexpr int n = 19;
  constexpr double step = 2 * open / n;
  for (int k = 0; k < n; ++k) {
    const double v = -open + step * k + .002;
    const V3 blade[4] = {T(-open, .002, v), T(open, .002, v), T(open, up, v + .021), T(-open, up, v + .021)};
    Sheet(f, blade);
  }
}

/** A sprinkler hanging out of the middle of a panel: a cup, its body, the red bulb between two arms, and the toothed plate. */
void Sprinkler(Piece& p, double x, double y, double z) {
  Base b;
  b.o = {x, y, z};
  Writer cup = W(p, Surface::TrofferHousing), m = cup, red = cup;
  Paint(cup, kPaint);
  Paint(m, kChrome);
  Paint(red, {.52f, .05f, .03f});
  Lathe(cup, b, {{.011, -.0095}, {.026, -.0075}, {.0345, -.0035}, {.036, .001}}, 12);
  Tube(m, b.At(0, -.008, 0), b.At(0, -.021, 0), .0085, .0085, 8);
  Disc(m, b.At(0, -.021, 0), {0, -1, 0}, .0085, 8);
  for (double e : {-1.0, 1.0}) Tube(m, b.At(e * .0072, -.020, 0), b.At(e * .0025, -.043, 0), .0017, .0014, 5);
  Tube(red, b.At(0, -.021, 0), b.At(0, -.041, 0), .0021, .0021, 6);
  Disc(m, b.At(0, -.0445, 0), {0, -1, 0}, .0135, 12);
  Disc(m, b.At(0, -.0430, 0), {0, 1, 0}, .0135, 12);
}

/** A smoke detector, dead like everything else that ought to notice. */
void Detector(Piece& p, double x, double y, double z) {
  Base b;
  b.o = {x, y, z};
  Writer w = W(p, Surface::TrofferHousing);
  Paint(w, {.97f, .92f, .78f});
  Lathe(w, b, {{0, -.043}, {.020, -.0425}, {.036, -.038}, {.0405, -.030}, {.0405, -.022}, {.050, -.016}, {.052, -.010}, {.052, .001}}, 16);
  Writer d = W(p, Surface::HoleDark);
  for (int k = 0; k < 12; ++k) { // the slits the air goes in by
    const double a = k * kPi / 6, c = std::cos(a), s = std::sin(a), h = .0072, r = .0410;
    const V3 at = b.At(c * r, -.026, s * r);
    d.Quad(Add(at, {-s * h, -.0016, c * h}), Add(at, {s * h, -.0016, -c * h}), Add(at, {s * h, .0016, -c * h}), Add(at, {-s * h, .0016, c * h}), {c, 0, s});
  }
}

/** Two sockets one above the other under a plate, 30 cm off the floor. */
void Socket(Piece& p, const Base& b, double old) {
  Writer w = W(p, Surface::TrofferHousing), d = W(p, Surface::HoleDark);
  Paint(w, {.93f, static_cast<float>(.88 - .05 * old), static_cast<float>(.74 - .14 * old)});
  Soft(w, b, -.035, -.0575, 0, .035, .0575, .0052, .0022);
  for (double e : {-1.0, 1.0}) {
    const Base q = b.On(0, e * .0195, .0052);
    Soft(w, q, -.0170, -.0138, 0, .0170, .0138, .0016, .0011);
    const auto Slot = [&](double x, double y, double hw, double hh) {
      d.Quad(q.At(x - hw, y - hh, .0018), q.At(x + hw, y - hh, .0018), q.At(x + hw, y + hh, .0018), q.At(x - hw, y + hh, .0018), q.z);
    };
    Slot(-.0063, .0032, .0010, .0042);
    Slot(.0063, .0032, .0010, .0034);
    Slot(0, -.0078, .0022, .0024);
  }
  Disc(w, b.At(0, 0, .0056), b.z, .0032, 8);
}

/** The middle of a stretch of a hole's rim: broken rather than sawn, the slab stands out here and falls back there. */
struct Rim { double in, out; };
Rim Broken(double along, double at, uint32_t salt) { return {.010 * Hash01(along, at, salt), .012 + .055 * Hash01(at, along, salt + 1)}; }

} // namespace

std::vector<CeilingThing> CeilingThings(const Rect& rect, const std::vector<Rect>& lamps, const RegionContent& c) {
  std::vector<CeilingThing> out;
  Room room{rect, lamps, {}};
  std::vector<Solid> solids;
  ContentSolids(c, 0, solids);
  for (const Solid& s : solids) room.walls.push_back(RectOf(s));
  const auto Over = [](double v, double by) { return static_cast<int>(std::floor(v / by)); };
  const auto Taken = [&](const Rect& q) { for (const CeilingThing& t : out) if (Overlaps(q, Grow(t.at, .01))) return true; return false; };
  // of every seven by seven panels at most one lets air in or out
  constexpr int kPatch = 7;
  constexpr double kSpan = kPatch * kTile;
  for (int k = Over(rect.z0, kSpan); k <= Over(rect.z1, kSpan); ++k)
    for (int i = Over(rect.x0, kSpan); i <= Over(rect.x1, kSpan); ++i) {
      const double luck = Hash01(i * 3.7, k * 3.7, 41u);
      if (luck > .62) continue;
      for (uint32_t t = 0; t < 4; ++t) {
        const Rect q = Cell(i * kPatch + static_cast<int>(kPatch * Hash01(i, k, 42 + t)), k * kPatch + static_cast<int>(kPatch * Hash01(k, i, 52 + t)));
        if (!room.Bare(q, .25)) continue;
        out.push_back({luck < .42 ? CeilingThing::Outlet : CeilingThing::Intake, q, Hash01(q.x0, q.z0, 61u)});
        break;
      }
    }
  // sprinklers in rows, as they are set out on a plan: three metres apart, a little more the other way
  const auto Mod = [](int v, int by) { return ((v % by) + by) % by; };
  for (int k = Over(rect.z0, kTile); k <= Over(rect.z1, kTile); ++k)
    for (int i = Over(rect.x0, kTile); i <= Over(rect.x1, kTile); ++i) {
      if (Mod(i, 5) != 2 || Mod(k, 6) != 3) continue;
      const bool other = Hash01(i * 1.3, k * 1.3, 71u) < .14;
      for (const auto& by : {std::pair<int, int>{0, 0}, {1, 0}, {0, 1}, {-1, 0}, {0, -1}}) { // moved over where something is in the way
        const Rect q = Cell(i + by.first, k + by.second);
        if (!room.Bare(q, .02) || Taken(q)) continue;
        out.push_back({other ? CeilingThing::Detector : CeilingThing::Sprinkler, q, 0});
        break;
      }
    }
  return out;
}

void CeilingThingPiece(Piece& p, const CeilingThing& t, double y) {
  switch (t.kind) {
    case CeilingThing::Outlet: Outlet(p, t.at.Cx(), t.at.Cz()); break;
    case CeilingThing::Intake: Intake(p, t.at.Cx(), t.at.Cz(), t.luck < .5); break;
    case CeilingThing::Sprinkler: Sprinkler(p, t.at.Cx(), y, t.at.Cz()); break;
    case CeilingThing::Detector: Detector(p, t.at.Cx(), y, t.at.Cz()); break;
  }
}

void Sockets(Piece& p, const Rect& rect, const RegionContent& c, int moving, double own) {
  std::vector<Solid> solids;
  ContentSolids(c, 0, solids);
  for (int k = 0; k < static_cast<int>(c.walls.size()); ++k) {
    const Wall& w = c.walls[static_cast<size_t>(k)];
    if (k == moving || w.Length() < 1.4) continue;
    const bool along = w.Horizontal();
    for (int e = -1; e <= 1; e += 2) {
      if (Hash01(w.x0 + w.x1, w.z0 + w.z1, 81u + static_cast<uint32_t>(e + 1)) > .42) continue;
      const double t = .35 + (w.Length() - .7) * Hash01(w.x0 - w.z1, w.z0 + w.x1, 91u + static_cast<uint32_t>(e + 1));
      const double x = along ? w.x0 + t : w.x0 + e * (kWallT / 2 + own), z = along ? w.z0 + e * (kWallT / 2 + own) : w.z0 + t;
      if (x < rect.x0 + .4 || x > rect.x1 - .4 || z < rect.z0 + .4 || z > rect.z1 - .4) continue;
      // nothing else stands there
      const Rect before = along ? Rect{x - .12, std::min(z + e * .01, z + e * .4), x + .12, std::max(z + e * .01, z + e * .4)} : Rect{std::min(x + e * .01, x + e * .4), z - .12, std::max(x + e * .01, x + e * .4), z + .12};
      bool bare = true;
      for (const Solid& s : solids) bare = bare && !Overlaps(before, RectOf(s));
      if (!bare) continue;
      const plan::P2 n = along ? plan::P2{0, static_cast<double>(e)} : plan::P2{static_cast<double>(e), 0};
      Socket(p, Hanging({x, z}, .30, n), Hash01(x, z, 95u));
    }
  }
}

void HoleSection(Piece& p, const Rect& h) {
  constexpr double kPile = .008, kSlab = .17, kWide = .8, kDeep = kHoleDepth;
  // the carpet was cut: its edge shows the lighter foot of the pile
  Writer pile = W(p, Surface::Carpet);
  Paint(pile, {1.f, .97f, .90f});
  // the slab it lay on is broken off below it, in lumps a hand wide
  Writer slab = W(p, Surface::ConcreteWall), iron = W(p, Surface::TrofferHousing);
  Paint(slab, {1.f, .93f, .80f});
  Paint(iron, {.25f, .14f, .08f});
  for (int side = 0; side < 4; ++side) {
    const bool along = side < 2;
    const double e = side % 2 ? 1 : -1, at = along ? (e < 0 ? h.z0 : h.z1) : (e < 0 ? h.x0 : h.x1), a = along ? h.x0 : h.z0, b = along ? h.x1 : h.z1;
    const V3 in = along ? V3{0, 0, -e} : V3{-e, 0, 0};
    // `back`: how far behind the rim
    const auto At = [&](double t, double y, double back) { return along ? V3{t, y, at + e * back} : V3{at + e * back, y, t}; };
    pile.Quad(At(a, -kPile, 0), At(b, -kPile, 0), At(b, 0, 0), At(a, 0, 0), in);
    const int n = std::max(3, static_cast<int>(std::lround((b - a) / .13)));
    for (int k = 0; k < n; ++k) {
      const double t0 = a + (b - a) * k / n, t1 = a + (b - a) * (k + 1) / n;
      // where two sides meet both stand on the corner's own line
      const auto Of = [&](int j, double t) { return j == 0 || j == n ? Rim{0, .03} : Broken(t, at, 101u + static_cast<uint32_t>(side)); };
      const Rim r0 = Of(k, t0), r1 = Of(k + 1, t1);
      const double m0 = k == 0 ? -.07 : -.045 - .05 * Hash01(t0, at, 111u), m1 = k + 1 == n ? -.07 : -.045 - .05 * Hash01(t1, at, 111u);
      const auto Lump = [&](V3 q0, V3 q1, V3 q2, V3 q3) {
        V3 nn = Norm(Cross(Sub(q2, q0), Sub(q3, q1)));
        if (Dot(nn, in) < 0) nn = {-nn.x, -nn.y, -nn.z};
        slab.Quad(q0, q1, q2, q3, nn);
      };
      Lump(At(t0, m0, r0.in), At(t1, m1, r1.in), At(t1, -kPile, .001), At(t0, -kPile, .001));
      Lump(At(t0, -kSlab, r0.out), At(t1, -kSlab, r1.out), At(t1, m1, r1.in), At(t0, m0, r0.in));
      if (k > 0 && k + 1 < n && Hash01(t0, at, 121u + static_cast<uint32_t>(side)) < .30) { // the end of a bar that was in it
        const double t = (t0 + t1) / 2, y = -.085 - .03 * Hash01(t, at, 131u), far = .05 + .10 * Hash01(at, t, 132u), bend = .05 * (Hash01(t, at, 133u) - .35);
        const V3 root = At(t, y, .05), tip = At(t + .02 * (Hash01(at, t, 134u) - .5), y - bend, -far);
        Tube(iron, root, tip, .0058, .0058, 7);
        Disc(iron, tip, Norm(Sub(tip, root)), .0058, 7);
      }
    }
  }
  // under it no more light than falls in: what hangs close below, and then nothing
  const Rect o = Grow(h, kWide);
  const bool alongX = h.W() < h.D();
  const double mid = alongX ? h.z0 + h.D() * (.3 + .4 * Hash01(h.x0, h.z0, 141u)) : h.x0 + h.W() * (.3 + .4 * Hash01(h.x0, h.z0, 141u));
  Writer beam = W(p, Surface::ConcreteWall), pipe = W(p, Surface::TrofferHousing);
  Paint(beam, {.46f, .40f, .31f});
  Paint(pipe, {.34f, .32f, .27f});
  Base b;
  b.o = alongX ? V3{h.Cx(), 0, mid} : V3{mid, 0, h.Cz()};
  if (!alongX) { b.x = {0, 0, 1}; b.z = {-1, 0, 0}; }
  const double half = (alongX ? o.W() : o.D()) / 2;
  Bar(beam, b, -half, -.420, -.072, half, -.396, .072, false, 1 | 2 | 4);
  Bar(beam, b, -half, -.650, -.012, half, -.420, .012, false, 1 | 2 | 4 | 8);
  Bar(beam, b, -half, -.674, -.072, half, -.650, .072, false, 1 | 2 | 4);
  const double beside = Hash01(h.z0, h.x0, 142u) < .5 ? -.24 : .24;
  Tube(pipe, b.At(-half, -.500, beside), b.At(half, -.512, beside * 1.06), .028, .028, 10);
  Writer dark = W(p, Surface::HoleDark);
  const double d = -kDeep;
  dark.Up(o.x0, o.z0, o.x1, o.z1, d);
  dark.Quad({o.x0, d, o.z0}, {o.x1, d, o.z0}, {o.x1, -kSlab, o.z0}, {o.x0, -kSlab, o.z0}, {0, 0, 1});
  dark.Quad({o.x0, d, o.z1}, {o.x1, d, o.z1}, {o.x1, -kSlab, o.z1}, {o.x0, -kSlab, o.z1}, {0, 0, -1});
  dark.Quad({o.x0, d, o.z0}, {o.x0, d, o.z1}, {o.x0, -kSlab, o.z1}, {o.x0, -kSlab, o.z0}, {1, 0, 0});
  dark.Quad({o.x1, d, o.z0}, {o.x1, d, o.z1}, {o.x1, -kSlab, o.z1}, {o.x1, -kSlab, o.z0}, {-1, 0, 0});
}

} // namespace parts
} // namespace mesh
} // namespace yr
