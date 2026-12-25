#include "Mesh/YRStairsMesh.h"

#include "YRPlantRoom.h"

namespace yr {
namespace mesh {

using namespace parts;
using plan::P2;
using namespace stairs;

namespace {

// ------------------------------------------------------------------ paint
struct Finish { Surface wall = Surface::PeelPaint, ceiling = Surface::ConcreteCeiling; Tint low, top, floor; double band = 1.2, skirt = 0; };
Finish FinishOf(const Level& L, int storey, int kind, P2 at) {
  const int theme = L.storeys[static_cast<size_t>(storey)].theme;
  Rng r(Hash(L.seed, static_cast<uint32_t>(storey), 820));
  static const Tint lows[] = {{.23f, .31f, .25f}, {.24f, .29f, .33f}, {.40f, .33f, .20f}, {.33f, .20f, .16f}, {.30f, .31f, .28f}};
  Finish f;
  f.low = lows[r.Int(5)];
  f.top = r.Chance(.5) ? Tint{.68f, .67f, .58f} : Tint{.62f, .64f, .60f};
  f.floor = {.50f, .48f, .44f};
  if (theme == 1) { f.wall = Surface::BlockWall; f.low = {.44f, .45f, .42f}; f.top = {.66f, .66f, .60f}; }
  if (theme == 3) { f.wall = Surface::ConcreteWall; f.low = f.top = {.62f, .61f, .57f}; }
  if (kind == Hall || kind == Doorway) return f;
  const double own = Hash01(at.x, at.z, 821);
  switch (kind) {
    case Machine: f.wall = Surface::BrickWall; f.low = {.44f, .40f, .37f}; f.top = {.66f, .62f, .57f}; f.floor = {.36f, .34f, .32f}; break;
    case TankRoom: f.wall = Surface::ConcreteWall; f.low = {.40f, .47f, .46f}; f.top = {.62f, .63f, .60f}; f.floor = {.42f, .43f, .41f}; break;
    case Lockers: f.wall = Surface::PeelPaint; f.low = own < .5 ? Tint{.36f, .44f, .42f} : Tint{.46f, .40f, .30f}; f.top = {.72f, .71f, .63f}; break;
    default: if (own < .4) { f.wall = Surface::BlockWall; f.low = f.top = {.60f, .59f, .54f}; } break;
  }
  return f;
}
const Tint& WellPaint(int k) {
  static const Tint all[] = {{.22f, .33f, .27f}, {.46f, .36f, .17f}, {.23f, .29f, .36f}, {.40f, .19f, .14f}, {.32f, .34f, .20f}, {.17f, .33f, .34f}, {.33f, .28f, .36f}, {.34f, .26f, .19f}, {.42f, .44f, .42f}};
  return all[k % 9];
}

P2 Mid(const plan::Shape& s) { P2 q{}; for (P2 v : s.p) q = q + v * (1.0 / static_cast<double>(s.p.size())); return q; }

void OnTheWall(Piece& p, const Level& L, int storey, int side, const plan::Chunk& c) {
  const plan::Plan& m = L.storeys[static_cast<size_t>(storey)].map;
  const plan::Side& s = m.sides[static_cast<size_t>(side)];
  const plan::Shape& o = m.shapes[static_cast<size_t>(s.shape)];
  if (s.y0 > 0 || o.kind == Doorway) return;
  WallSpace w(m, side);
  if (w.l < .7) return;
  Rng r(Hash(L.seed, static_cast<uint32_t>(side * 20 + storey), 822));
  const bool room = o.kind != Hall;
  const Finish f = FinishOf(L, storey, o.kind, Mid(o));
  w.TakeThings(c.props);
  Wear age;
  age.damp = .30; age.cracks = .26; age.scuffs = .22; age.strong = .62;
  age.gaps = f.wall == Surface::PeelPaint ? .16 : 0;
  age.gap[0] = age.gap[1] = kSheetBricks;
  age.from = .5; age.to = 2.0;
  age.bare = {.80f, .74f, .70f};
  Gaps(p, w, r, age);
  AgeWall(p, w, r, age);
  const double free = room ? w.high : 2.15; // pipes run above
  double t = 0;
  for (int k = std::max(1, static_cast<int>(w.l / (room ? 1.7 : 3.0))); k > 0; --k) {
    if (r.Chance(room ? .2 : .35)) continue;
    const int what = r.Int(room ? 13 : 9);
    if (what <= 1) { const bool big = r.Chance(.4); const double bw = big ? .30 : .16, bh = big ? .40 : .20, y = 1.35; if (w.Find(r, bw + .04, y - bh / 2, free - .03, &t)) JunctionBoxOn(p, w.At(t, y), bw, bh, free - y, r); }
    else if (what == 2) { if (r.Chance(.5) && w.Find(r, .32, .85, 1.55, &t)) Extinguisher(p, w.At(t, 1.15)); }
    else if (what == 3) { if (r.Chance(.5) && w.Find(r, .74, .80, 1.56, &t)) HoseReel(p, w.At(t, 1.18), {.46f, .08f, .06f}); }
    else if (what == 4) { const double vw = r.Range(.3, .6), y = room ? w.high - .5 : 1.92; if (w.Find(r, vw + .06, y - .17, y + .17, &t)) Vent(p, w.At(t, y), vw, .26, {.34f, .35f, .33f}); }
    else if (what == 5) { if (w.Find(r, .36, 1.25, 1.75, &t)) { const double roll = r.Range(-.05, .05); Leaflet(p, w.At(t, 1.5, .004).Roll(roll), r.Chance(.5) ? kSheetNotice : kSheetMind, 0, {.86f, .84f, .76f}); } }
    else if (what == 6) { if (w.Find(r, .32, 0, .34, &t)) Bucket(p, w.Foot(t, .02), {.34f, .36f, .36f}); }
    else if (what == 7) { if (w.Find(r, .12, 0, free - .02, &t)) { const double rad = r.Range(.022, .045); Riser(p, w.Foot(t, 0), w.high, rad, {.40f, .42f, .40f}); } }
    else if (what == 8) { if (w.Find(r, .5, 0, .5, &t)) { const double a = r.Range(.22, .3), b = r.Range(.2, .26), h = r.Range(.18, .3); Carton(p, w.Foot(t, .02), a, b, h, r); } }
    else if (what == 9) { const double bw = r.Range(.8, 1.3); if (w.Find(r, bw, 1.15, 1.85, &t)) ToolBoardOn(p, w.At(t, 1.5), bw, .64, r); }
    else if (what == 10) { const double bw = r.Range(.7, 1.2); if (w.Find(r, bw + .1, 1.35, 1.95, &t)) WallShelf(p, w.At(t, 1.52), bw, .22, {.50f, .40f, .28f}, .7, r); }
    else if (what == 11) { const double bw = r.Range(.6, 1.0); if (w.Find(r, bw + .1, .72, 1.72, &t)) Hooks(p, w.At(t, 1.64), bw, {.50f, .40f, .28f}, .5, r); }
    else { if (w.Find(r, .80, 1.12, 1.84, &t)) NoticeBoard(p, w.At(t, 1.48), .72, .56, {.50f, .40f, .28f}, {.46f, .33f, .19f}, r, {kSheetNotice, kSheetNote, kSheetPlan, kSheetHours, kSheetRules}); }
  }
}

} // namespace

namespace {
/** A tube that does not light any more, in a room that has no other: its ends still glow a little, or one could not find the way out again. */
constexpr double kDying = .09;
bool Dying(const plan::Plan& m, const plan::Lamp& l) {
  const int in = l.power > 0 ? -1 : m.TopAt({l.x, l.z});
  return in >= 0 && m.shapes[static_cast<size_t>(in)].kind != Hall;
}
} // namespace

ChunkBuild BuildStairsChunk(const Level& L, int storey, int chunk) {
  ChunkBuild out;
  out.chunk = chunk;
  const Storey& st = L.storeys[static_cast<size_t>(storey)];
  const plan::Plan& m = st.map;
  const plan::Chunk& c = m.chunks[static_cast<size_t>(chunk)];
  Rng r(Hash(L.seed, static_cast<uint32_t>(chunk * 20 + storey), 823));
  for (int k : c.shapes) {
    const plan::Shape& s = m.shapes[static_cast<size_t>(k)];
    if (s.solid || s.kind == Landing) continue;
    const Finish f = FinishOf(L, storey, s.kind, Mid(s));
    LayFlat(out.main, m, k, false, {Surface::ConcreteFloor, f.floor, .4f}, {f.ceiling, {.52f, .50f, .46f}, .3f}, st.turn);
    if (s.kind == Doorway) continue;
    AgeFloor(out.main, m, k, s.kind == Hall ? 15 : 11, .75);
    AgeCeiling(out.main, m, k, 26, .5);
    Litter(out.main, m, k, s.kind == Hall ? 46 : 12, {kSheetNews, kSheetCrumpled, kSheetShreds, kSheetNote, kSheetPlan, kSheetReceipt}, 824);
    if (s.kind == Hall && r.Chance(.12)) { const P2 q = Mid(s), e = plan::Unit(s.p[1] - s.p[0]); if (m.TopAt(q) == k && m.Clear(q, 1) > .5) DrainAt(out.main, q, std::atan2(e.z, e.x), .5, .24); }
  }
  for (int k : c.sides) {
    const plan::Side& s = m.sides[static_cast<size_t>(k)];
    const plan::Shape& o = m.shapes[static_cast<size_t>(s.shape)];
    if (o.kind == Landing) continue;
    const Finish f = FinishOf(L, storey, o.kind, Mid(o));
    WallLook look;
    look.low = look.mid = f.wall;
    look.lowT = f.low;
    look.midT = f.top;
    look.band = f.band;
    if (f.wall == Surface::PeelPaint && o.kind != Doorway) look.courses = {{f.band, f.wall, f.low}, {f.band + .03, Surface::Metal, {.09f, .09f, .08f}}, {9, f.wall, f.top}};
    DressWall(out, m, k, look, {}, false);
    if (s.y0 <= 0) OnTheWall(out.main, L, storey, k, c);
  }
  for (int k : c.props) PlantThing(out, m.props[static_cast<size_t>(k)]);
  for (int k : c.lamps) {
    const plan::Lamp& l = m.lamps[static_cast<size_t>(k)];
    PlantTube(out.main, l, m.HeightAt({l.x, l.z}), l.power > 0);
    if (!Dying(m, l)) continue;
    Writer w = W(out.main, Surface::WarmTube);
    Paint(w, {1.f, .66f, .42f}, .16);
    const double dx = std::cos(l.turn), dz = std::sin(l.turn);
    for (double e : {-1.0, 1.0}) Tube(w, {l.x + dx * e * .515, l.y, l.z + dz * e * .515}, {l.x + dx * e * .570, l.y, l.z + dz * e * .570}, .0174, .0174, 8);
  }
  for (int k : st.pipesOf[static_cast<size_t>(chunk)]) { const Pipe& i = st.pipes[static_cast<size_t>(k)]; PlantPipe(out.main, {i.a.x, i.y, i.a.z}, {i.b.x, i.y, i.b.z}, i.r, i.look); }
  // iron frames in the doorways, now and then with a leaf that stands open against the wall
  for (int k : c.shapes) {
    const plan::Shape& s = m.shapes[static_cast<size_t>(k)];
    if (s.solid || s.kind != Doorway) continue;
    P2 e = s.p[1] - s.p[0], q = s.p[3] - s.p[0];
    const P2 mid = Mid(s);
    if (plan::Length(e) > plan::Length(q)) std::swap(e, q); // e: through it, q: across
    const double deep = plan::Length(e) / 2, wide = plan::Length(q) / 2;
    if (wide > .62 || deep > .5) continue;
    Base b = Standing(mid.x, mid.z, std::atan2(q.z, q.x), Hash01(mid.x, mid.z, 5));
    Writer w = W(out.main, Surface::Metal);
    static const Tint paints[] = {{.30f, .33f, .31f}, {.38f, .30f, .20f}, {.24f, .30f, .34f}, {.40f, .15f, .10f}};
    Paint(w, paints[static_cast<int>(Hash01(mid.z, mid.x, 6) * 4)]);
    for (double x : {-1.0, 1.0}) Bar(w, b, std::min(x * wide, x * (wide - .05)), 0, -deep - .012, std::max(x * wide, x * (wide - .05)), kDoorHigh, deep + .012, true, 4 | 8);
    Bar(w, b, -wide + .05, kDoorHigh - .05, -deep - .012, wide - .05, kDoorHigh, deep + .012, false, 0);
  }
  return out;
}

// ---------------------------------------------------------------------------------------------------- a storey of a well

namespace {

struct WellMaker {
  const Level& L;
  const Well& w;
  int storey, look;
  Piece& p;
  Frame f;
  Rng r;
  WellMaker(const Level& level, int well, int s, int how, Piece& out)
      : L(level), w(level.wells[well]), storey(s), look(how), p(out), f(w.at.x, w.at.z, w.turn), r(Hash(level.seed, static_cast<uint32_t>(well * 20 + s), 830)) {}
  double Lid() const { return look & kWellTop ? kHigh - .3 : 1e9; }

  /** A piece of wall from (u0, v0) to (u1, v1), seen from inside, in the paint of the well. */
  void Wall(double u0, double v0, double u1, double v1, double y0, double y1, double line) {
    const double l = std::hypot(u1 - u0, v1 - v0);
    const V3 n = f.Dir((v1 - v0) / l, 0, -(u1 - u0) / l); // to the left as one goes from the first end to the second
    y1 = std::min(y1, Lid());
    const auto part = [&](double a, double b, Tint t, Surface s, float k0, float k1) {
      a = std::max(a, y0); b = std::min(b, y1);
      if (b - a < 1e-6) return;
      Writer q = W(p, s);
      Paint(q, t);
      const double from = u0 + v0;
      const V3 c[4] = {f.At(u0, a, v0), f.At(u1, a, v0 + (v1 - v0)), f.At(u1, b, v1), f.At(u0, b, v0)};
      Face(q, c, n, {from, -a, from + l, -a, from + l, -b, from, -b}, {k0, k0, k1, k1});
    };
    const Tint low = WellPaint(w.paint), top{.70f, .69f, .61f};
    // the band follows the landings: every landing its own
    if (line > 0) part(-.2, line, top, Surface::PeelPaint, 1, .8f); // below a half landing: still the wall of the one before
    part(line > 0 ? line : -.2, line + .22, low, Surface::PeelPaint, .62f, 1);
    part(line + .22, line + 1.25, low, Surface::PeelPaint, 1, 1);
    part(line + 1.25, line + 1.28, {.09f, .09f, .08f}, Surface::Metal, 1, 1);
    part(line + 1.28, 9, top, Surface::PeelPaint, 1, .92f);
  }
  /** The wall beside a flight: its band climbs with it, and that of the flight a storey below reaches up into it. */
  void Slope(double side, bool up) { // up: the flight that starts on this storey's landing
    const V3 n = f.Dir(-side, 0, 0);
    const Tint low = WellPaint(w.paint), top{.70f, .69f, .61f}, line{.09f, .09f, .08f};
    const double lid = std::min(kHigh - .2, Lid());
    // cut upright into tenths, and wherever one of its lines leaves this storey's piece of wall: between two cuts every line is straight
    std::vector<double> cuts;
    for (int k = 0; k <= 10; ++k) cuts.push_back(k / 10.0);
    for (double below : {-kHigh, 0.0}) for (double d : {-kRise, .24, 1.25, 1.28}) for (double at : {-.2, lid}) {
      const double t = (at - below - d - (up ? 0 : kHigh / 2)) / (kHigh / 2);
      if (t > 0 && t < 1) cuts.push_back(t);
    }
    std::sort(cuts.begin(), cuts.end());
    cuts.erase(std::unique(cuts.begin(), cuts.end(), [](double a, double b) { return b - a < 1e-6; }), cuts.end());
    for (size_t k = 0; k + 1 < cuts.size(); ++k) {
      double y[2], v[2];
      for (size_t e = 0; e < 2; ++e) { const double t = cuts[k + e]; v[e] = (up ? -1 : 1) * kGapV * (1 - 2 * t); y[e] = (up ? 0 : kHigh / 2) + kHigh / 2 * t; }
      double from[2] = {-.2, -.2};
      const auto zone = [&](double d, Tint t, Surface s, float k0, float k1) { // up to `d` above the flight
        double to[2];
        for (int e = 0; e < 2; ++e) to[e] = std::max(from[e], std::min(lid, y[e] + d));
        if (to[0] - from[0] > 1e-5 || to[1] - from[1] > 1e-5) {
          Writer q = W(p, s);
          Paint(q, t);
          const V3 c[4] = {f.At(side * kHalfU, from[0], v[0]), f.At(side * kHalfU, from[1], v[1]), f.At(side * kHalfU, to[1], v[1]), f.At(side * kHalfU, to[0], v[0])};
          if (to[1] - from[1] > 1e-5) Face(q, c, n, {v[0], -from[0], v[1], -from[1], v[1], -to[1], v[0], -to[0]}, {k0, k0, k1, k1});
          else { // it runs out into a point there: begun at the other end, or which way it faces is not known
            const V3 e[4] = {c[3], c[0], c[1], c[1]};
            Face(q, e, n, {v[0], -to[0], v[0], -from[0], v[1], -from[1], v[1], -from[1]}, {k1, k0, k0, k0});
          }
        }
        from[0] = to[0];
        from[1] = to[1];
      };
      for (double below : {-kHigh, 0.0}) {
        zone(below - kRise, top, Surface::PeelPaint, 1, .8f); // the steps are a little flatter than the line from landing to landing
        zone(below + .24, low, Surface::PeelPaint, .62f, 1);
        zone(below + 1.25, low, Surface::PeelPaint, 1, 1);
        zone(below + 1.28, line, Surface::Metal, 1, 1);
      }
      zone(9, top, Surface::PeelPaint, 1, .92f);
    }
  }
  void Flight(bool up) {
    const double s = up ? 1 : -1, y0 = up ? 0 : kHigh / 2, in = up ? -kGapU : kGapU, out = up ? -kHalfU : kHalfU;
    const double lo = std::min(in, out), hi = std::max(in, out);
    Writer c = W(p, Surface::ConcreteFloor), m = W(p, Surface::Metal);
    c.a = .1f;
    for (int k = 0; k <= kSteps; ++k) { // the last riser belongs to the landing, and stands just before its edge
      const double y = y0 + k * kRise, v = s * (-kGapV + k * kTread - (k == kSteps ? .002 : 0)), e = v + s * kTread;
      if (y + kRise > Lid()) break;
      Paint(c, {.50f, .49f, .45f}, .80);
      const V3 a[4] = {f.At(lo, y, v), f.At(hi, y, v), f.At(hi, y + kRise, v), f.At(lo, y + kRise, v)};
      Face(c, a, f.Dir(0, 0, -s), {lo, -y, hi, -y, hi, -y - kRise, lo, -y - kRise}, {.6f, .6f, 1, 1});
      if (k == kSteps) break;
      const double worn = .92 + .12 * Hash01(k + storey * 11, w.at.x, 831);
      Paint(c, {.58f, .57f, .52f}, worn);
      const V3 b[4] = {f.At(lo, y + kRise, v), f.At(hi, y + kRise, v), f.At(hi, y + kRise, e), f.At(lo, y + kRise, e)};
      Face(c, b, {0, 1, 0}, {lo, v, hi, v, hi, e, lo, e}, {1, 1, .62f, .62f});
      // an iron edge, worn bright in the middle
      Paint(m, {.30f, .29f, .27f});
      const V3 q[4] = {f.At(lo + .03, y + kRise + .002, v), f.At(hi - .03, y + kRise + .002, v), f.At(hi - .03, y + kRise + .002, v + s * .045), f.At(lo + .03, y + kRise + .002, v + s * .045)};
      Face(m, q, {0, 1, 0}, {lo, v, hi, v, hi, v + .04, lo, v + .04}, {1, 1, 1, 1});
      // its side, towards the gap
      Paint(c, {.62f, .61f, .55f});
      const double under = y - .17, under2 = under + kRise;
      const V3 g[4] = {f.At(in, under, v), f.At(in, under2, e), f.At(in, y + kRise, e), f.At(in, y + kRise, v)};
      Face(c, g, f.Dir(up ? 1 : -1, 0, 0), {v, -under, e, -under2, e, -y - kRise, v, -y - kRise}, {.8f, .8f, 1, 1});
    }
    // from below, smooth
    const double steps = std::min<double>(kSteps, std::floor((Lid() - y0) / kRise) - 1);
    if (steps < 1) return;
    Writer u = W(p, Surface::ConcreteCeiling);
    Paint(u, {.62f, .60f, .55f});
    const double v0 = -s * kGapV, v1 = v0 + s * steps * kTread, a0 = y0 - .17, a1 = a0 + steps * kRise, l = std::hypot(steps * kTread, steps * kRise);
    const V3 n = Norm(f.Dir(0, -kTread, s * kRise));
    const V3 q[4] = {f.At(lo, a0, v0), f.At(hi, a0, v0), f.At(hi, a1, v1), f.At(lo, a1, v1)};
    Face(u, q, n, {lo, 0, hi, 0, hi, l, lo, l}, {.8f, .8f, .8f, .8f});
  }
  void Slab(double v0, double v1, double y, double edge) { // a landing, and its edge towards the gap and the flights
    Writer c = W(p, Surface::ConcreteFloor), u = W(p, Surface::ConcreteCeiling);
    c.a = .35f;
    Paint(c, {.56f, .55f, .50f});
    const V3 a[4] = {f.At(-kHalfU, y, v0), f.At(kHalfU, y, v0), f.At(kHalfU, y, v1), f.At(-kHalfU, y, v1)};
    const double wall = std::abs(v0) > std::abs(v1) ? 0 : 1;
    Face(c, a, {0, 1, 0}, {-kHalfU, v0, kHalfU, v0, kHalfU, v1, -kHalfU, v1}, {wall > 0 ? 1.f : .6f, wall > 0 ? 1.f : .6f, wall > 0 ? .6f : 1.f, wall > 0 ? .6f : 1.f});
    Paint(u, {.62f, .60f, .55f});
    const V3 b[4] = {f.At(-kHalfU, y - .2, v0), f.At(kHalfU, y - .2, v0), f.At(kHalfU, y - .2, v1), f.At(-kHalfU, y - .2, v1)};
    Face(u, b, {0, -1, 0}, {-kHalfU, v0, kHalfU, v0, kHalfU, v1, -kHalfU, v1}, {.75f, .75f, .75f, .75f});
    Paint(c, {.60f, .59f, .54f});
    const V3 e[4] = {f.At(-kHalfU, y - .2, edge), f.At(kHalfU, y - .2, edge), f.At(kHalfU, y, edge), f.At(-kHalfU, y, edge)};
    Face(c, e, f.Dir(0, 0, edge > 0 ? -1 : 1), {-kHalfU, -y + .2, kHalfU, -y + .2, kHalfU, -y, -kHalfU, -y}, {.8f, .8f, 1, 1});
  }
  static constexpr Tint kIron{.085f, .10f, .095f};
  /** A rail from a to b, its foot below by `drop`, with bars. */
  void Rail(V3 a, V3 b, double drop, int bars) {
    Writer m = W(p, Surface::Metal), g = W(p, Surface::Gloss);
    Paint(g, {.16f, .055f, .04f}); // plastic drawn over the iron, dark red once
    Tube(g, a, b, .024, .024, 8);
    for (const V3& e : {a, b}) Ball(g, e, .0245, 8, 4);
    Paint(m, kIron);
    const V3 down{0, -drop + .085, 0};
    Tube(m, Add(a, down), Add(b, down), .012, .012, 5);
    Tube(m, Add(a, {0, -.07, 0}), Add(b, {0, -.07, 0}), .010, .010, 5);
    for (int k = 0; k < bars; ++k) {
      const double t = (k + .5) / bars;
      const V3 q{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
      if (r.Chance(.03)) continue; // one is missing here and there
      const double lean = r.Chance(.06) ? r.Range(-.03, .03) : 0;
      Tube(m, Add(q, {0, -.07, 0}), Add(q, {lean, -drop + .085, 0}), .0065, .0065, 4);
    }
  }
  void Rails() {
    const auto low = [&](double y) { return y < Lid() - .05; };
    const double g = kGapU + .025;
    // posts at the four corners of the gap
    Writer m = W(p, Surface::Metal);
    Paint(m, kIron);
    for (double u : {-g, g}) {
      Tube(m, f.At(u, -.02, -kGapV - .02), f.At(u, kRail + .01, -kGapV - .02), .018, .018, 6);
      if (low(kHigh / 2 + kRail)) Tube(m, f.At(u, kHigh / 2 - .02, kGapV + .02), f.At(u, kHigh / 2 + kRail + .01, kGapV + .02), .018, .018, 6);
    }
    Rail(f.At(-g, kRise + kRail - .10, -kGapV), f.At(-g, kHigh / 2 + kRail - .02, kGapV), kRail - .16, 19);
    Writer h = W(p, Surface::Gloss); // where a flight begins its rail is higher than that of the landing: a short upright piece
    Paint(h, {.16f, .055f, .04f});
    Tube(h, f.At(-g, kRail, -kGapV - .02), f.At(-g, kRise + kRail - .10, -kGapV), .024, .024, 8);
    if (low(kHigh / 2 + kRise + kRail)) Tube(h, f.At(g, kHigh / 2 + kRail, kGapV + .02), f.At(g, kHigh / 2 + kRise + kRail - .10, kGapV), .024, .024, 8);
    if (low(kHigh / 2 + kRail)) {
      Rail(f.At(-g, kHigh / 2 + kRail, kGapV + .02), f.At(g, kHigh / 2 + kRail, kGapV + .02), kRail, 5);
      if (low(kHigh)) Rail(f.At(g, kHigh / 2 + kRise + kRail - .10, kGapV), f.At(g, kHigh + kRail - .02, -kGapV), kRail - .16, 19);
      else { // it runs into the ceiling
        const double t = (Lid() - (kHigh / 2 + kRise + kRail - .10)) / (kHigh / 2 - kRise + .08);
        Rail(f.At(g, kHigh / 2 + kRise + kRail - .10, kGapV), f.At(g, Lid(), kGapV * (1 - 2 * t)), kRail - .16, std::max(1, static_cast<int>(19 * t)));
      }
    }
    Guard(w.bend[storey]);
  }
  /** Before the gap on this storey's landing. */
  void Guard(Bend how) {
    const double g = kGapU + .025, v = -kGapV - .02;
    if (how == Bend::None) { Rail(f.At(-g, kRail, v), f.At(g, kRail, v), kRail, 5); return; }
    Writer m = W(p, Surface::Metal), h = W(p, Surface::Gloss);
    if (how == Bend::Torn) { // only its ends are left
      Paint(h, {.16f, .055f, .04f});
      Paint(m, kIron);
      for (double s : {-1.0, 1.0}) {
        Tube(h, f.At(s * g, kRail, v), f.At(s * (g - .13), kRail - .03, v + .03), .024, .020, 8);
        Ball(h, f.At(s * g, kRail, v), .0245, 8, 4);
        Disc(h, f.At(s * (g - .13), kRail - .03, v + .03), Norm(f.Dir(-s * .13, -.03, .03)), .020, 8);
        Tube(m, f.At(s * g, .085, v), f.At(s * (g - .2), .075, v - .05), .012, .011, 5);
        Tube(m, f.At(s * (g - .09), .08, v - .01), f.At(s * (g - .15), .55, v + .05), .0065, .0065, 4);
      }
      return;
    }
    // pushed in: a basket that hangs in the gap; or pushed back over the landing
    const bool into = how == Bend::Into;
    const double reach = into ? kCrook - .04 : -.26, sag = into ? .58 : .12;
    const int n = 10;
    const auto top = [&](double t) { const double q = std::sin(kPi * t); return f.At(-g + 2 * g * t, kRail - sag * std::pow(q, .8), v + reach * std::pow(q, .7)); };
    const auto foot = [&](double t) { const double q = std::sin(kPi * t); return f.At(-g + 2 * g * t, .085 - (into ? .10 : 0) * q, v + reach * .55 * std::pow(q, .7)); };
    Paint(h, {.16f, .055f, .04f});
    Paint(m, kIron);
    for (int k = 0; k < n; ++k) {
      const double a = static_cast<double>(k) / n, b = static_cast<double>(k + 1) / n;
      if (!(into && k == 4)) Tube(h, top(a), top(b), .024, .024, 8); else Tube(m, top(a), top(b), .016, .016, 6); // its cover has split there
      if (k != 4) Ball(h, top(a), .0245, 8, 4);
      if (k + 1 == n) Ball(h, top(b), .0245, 8, 4);
      Tube(m, foot(a), foot(b), .012, .012, 5);
      Tube(m, Add(top(a), {0, -.07, 0}), Add(top(b), {0, -.07, 0}), .010, .010, 5);
    }
    for (int k = 1; k < 6; ++k) { const double t = k / 6.0, q = t + .05 * std::sin(k * 2.3); Tube(m, Add(top(q), {0, -.07, 0}), foot(t), .0065, .0065, 4); }
    if (into) for (int k = 0; k < 3; ++k) { const double t = .3 + .2 * k; Tube(m, foot(t), Add(top(1 - t), {0, -.10, 0}), .0065, .0065, 4); } // bars torn loose and caught across it
  }

  void Lamp(const Base& b, bool burns, bool warm) { // a glass in an iron ring on the wall
    Writer m = W(p, Surface::Metal), g = W(p, !burns ? Surface::Gloss : warm ? Surface::WarmTube : Surface::TubeLens);
    Paint(m, {.20f, .21f, .20f});
    const Base q = b.Tip(kPi / 2); // y out of the wall
    Lathe(m, q, {{.155, 0}, {.155, .035}, {.135, .05}, {.118, .05}}, 14);
    if (!burns) Paint(g, {.40f, .41f, .39f});
    Lathe(g, q.On(0, .045, 0), {{.115, 0}, {.108, .035}, {.075, .062}, {0, .072}}, 14);
    for (int k = 0; k < 2; ++k) { const double a = k * kPi / 2 + .4; V3 last = q.At(.14 * std::cos(a), .05, .14 * std::sin(a)); for (int j = 1; j <= 6; ++j) { const double t = kPi * j / 6, x = .14 * std::cos(t), y = .05 + .085 * std::sin(t); const V3 at = q.At(x * std::cos(a), y, x * std::sin(a)); Tube(m, last, at, .004, .004, 4); last = at; } }
  }

  void Make(bool lit, bool warm, bool second) {
    const bool door = w.Opens(storey);
    // the two ends and the two sides
    if (door) {
      Wall(kHalfU, -kHalfV, kDoorWide / 2, -kHalfV, -.2, kHigh - .2, 0);
      Wall(-kDoorWide / 2, -kHalfV, -kHalfU, -kHalfV, -.2, kHigh - .2, 0);
      Wall(kDoorWide / 2, -kHalfV, -kDoorWide / 2, -kHalfV, kDoorHigh, kHigh - .2, 0);
      Writer m = W(p, Surface::Metal); // its frame
      Paint(m, WellPaint(w.paint), .55);
      Block(m, f, -kDoorWide / 2 - .05, 0, -kHalfV, -kDoorWide / 2, kDoorHigh + .05, -kHalfV + .015);
      Block(m, f, kDoorWide / 2, 0, -kHalfV, kDoorWide / 2 + .05, kDoorHigh + .05, -kHalfV + .015);
      Block(m, f, -kDoorWide / 2, kDoorHigh, -kHalfV, kDoorWide / 2, kDoorHigh + .05, -kHalfV + .015, true, true);
    } else Wall(kHalfU, -kHalfV, -kHalfU, -kHalfV, -.2, kHigh - .2, 0);
    Wall(-kHalfU, kHalfV, kHalfU, kHalfV, -.2, kHigh - .2, kHigh / 2);
    // beside the landings
    Wall(-kHalfU, -kHalfV, -kHalfU, -kGapV, -.2, kHigh - .2, 0);
    if (look & kWellOut) {
      constexpr double m = -(kHalfV + kGapV) / 2;
      Wall(kHalfU, -kGapV, kHalfU, m + .5, -.2, kHigh - .2, 0);
      Wall(kHalfU, m - .5, kHalfU, -kHalfV, -.2, kHigh - .2, 0);
      Wall(kHalfU, m + .5, kHalfU, m - .5, 2.1, kHigh - .2, 0);
    } else Wall(kHalfU, -kGapV, kHalfU, -kHalfV, -.2, kHigh - .2, 0);
    Wall(-kHalfU, kGapV, -kHalfU, kHalfV, -.2, kHigh - .2, kHigh / 2);
    Wall(kHalfU, kHalfV, kHalfU, kGapV, -.2, kHigh - .2, kHigh / 2);
    Slope(-1, true);
    Slope(1, false);
    Slab(-kHalfV, -kGapV, 0, -kGapV);
    if (kHigh / 2 < Lid()) Slab(kGapV, kHalfV, kHigh / 2, kGapV);
    Flight(true);
    Flight(false);
    Rails();
    if (look & kWellTop) { // the stairs run into it
      Writer u = W(p, Surface::ConcreteCeiling);
      Paint(u, {.60f, .58f, .54f});
      const V3 q[4] = {f.At(-kHalfU, Lid(), -kHalfV), f.At(kHalfU, Lid(), -kHalfV), f.At(kHalfU, Lid(), kHalfV), f.At(-kHalfU, Lid(), kHalfV)};
      Face(u, q, {0, -1, 0}, {-kHalfU, -kHalfV, kHalfU, -kHalfV, kHalfU, kHalfV, -kHalfU, kHalfV}, {.8f, .8f, .8f, .8f});
    }
    if (look & kWellFloor) {
      Writer u = W(p, Surface::ConcreteFloor);
      u.a = .7f;
      Paint(u, {.44f, .43f, .40f});
      const V3 q[4] = {f.At(-kHalfU, .002, -kGapV), f.At(kHalfU, .002, -kGapV), f.At(kHalfU, .002, kHalfV), f.At(-kHalfU, .002, kHalfV)};
      Face(u, q, {0, 1, 0}, {-kHalfU, -kGapV, kHalfU, -kGapV, kHalfU, kHalfV, -kHalfU, kHalfV}, {1, 1, .6f, .6f});
      const V3 at = f.At(0, .003, .3);
      Mark(p, kStainPatch, at, f.Dir(1.1, 0, 0), f.Dir(0, 0, 1.1), {0, 1, 0}, .8);
    }
    if (w.Barred(storey)) Grating();

    // lamps: over the half landing, and a small one by the door
    if (kHigh / 2 + 2.3 < Lid() + .8) Lamp(OnWall(r.Range(-.5, .5), std::min(kHigh / 2 + 2.2, Lid() - .2), kHalfV), lit, warm);
    if (door && second) Lamp(OnWall(kDoorWide / 2 + .42, 2.42, -kHalfV), true, true);
    Walls();
  }
  /** Seen from inside, on one of the two ends. */
  Base OnWall(double u, double y, double v) const {
    Base b;
    const double s = v > 0 ? -1 : 1;
    b.o = f.At(u, y, v);
    b.x = f.Dir(s, 0, 0);
    b.z = f.Dir(0, 0, s);
    return b;
  }
  Base OnSide(double side, double y, double v) const {
    Base b;
    b.o = f.At(side * kHalfU, y, v);
    b.x = f.Dir(0, 0, side);
    b.z = f.Dir(-side, 0, 0);
    return b;
  }
  void Grating() {
    Writer m = W(p, Surface::Metal);
    Paint(m, {.36f, .30f, .13f});
    const double u0 = -kHalfU + .01, u1 = -kGapU - .04, v = -kGapV, y1 = 2.62;
    for (double u : {u0 + .02, (u0 + u1) / 2, u1 - .02}) Block(m, f, u - .02, 0, v - .02, u + .02, y1, v + .02);
    for (double y : {.06, 1.3, y1 - .04}) Block(m, f, u0, y - .02, v - .02, u1, y + .02, v + .02, true, true);
    Paint(m, {.42f, .40f, .34f});
    for (double y = .10; y < y1 - .3; y += .115) { // wire, crossed
      Tube(m, f.At(u0, y, v), f.At(u1, y + .115 * 2.4, v), .003, .003, 3);
      Tube(m, f.At(u0, y + .115 * 2.4, v), f.At(u1, y, v), .003, .003, 3);
    }
    // a chain and its lock
    Paint(m, {.22f, .21f, .20f});
    const V3 k = f.At(u1 - .03, 1.1, v - .03);
    for (int j = 0; j < 5; ++j) { const double a = j * 1.25; Tube(m, Add(k, {0, -.03 * j, 0}), Add(k, f.Dir(.03 * std::cos(a), -.03 * (j + 1), .03 * std::sin(a))), .006, .006, 5); }
    Block(m, f, u1 - .065, .86, v - .06, u1 - .005, .93, v - .03, true, true);
  }
  void Walls() {
    // where the number of the storey should be there is only its board
    Writer b = W(p, Surface::Plaster), g = W(p, Surface::Metal);
    const Base at = OnWall(-(kDoorWide / 2 + .55), 1.72, -kHalfV);
    Paint(b, {.80f, .79f, .72f});
    Bar(b, at, -.19, -.24, 0, .19, .24, .008, true, 16);
    Paint(g, {.20f, .20f, .19f});
    for (double x : {-.165, .165}) for (double y : {-.215, .215}) Disc(g, at.At(x, y, .009), at.z, .006, 6);
    // what has run down, cracks, scuffs from what was carried by
    for (int k = 0; k < 11; ++k) {
      static const int cells[] = {kStainRun, kStainRustRun, kStainRun, kStainCrack, 5, kStainPatch, kStainScuff, kStainSoot};
      const int cell = cells[r.Int(8)], where = r.Int(4);
      const double wide = r.Range(.18, .5), tall = r.Range(.3, .8), y = std::min(r.Range(.6, 2.6), Lid() - tall - .05), k1 = r.Range(.4, .95);
      if (y < tall) continue;
      Base q;
      if (where < 2) { const double side = where ? 1 : -1, v = r.Range(-kHalfV + .5, kHalfV - .5); if ((look & kWellOut) && side > 0 && v < 0) continue; q = OnSide(side, y, v); }
      else { const double u = r.Range(-kHalfU + .5, kHalfU - .5), v = where == 2 ? kHalfV : -kHalfV; if (v < 0 && w.Opens(storey) && std::abs(u) < .5 + wide) continue; q = OnWall(u, y, v); }
      Mark(p, cell, q.At(0, 0, .002), q.Dir(wide, 0, 0), q.Dir(0, -tall, 0), q.z, k1);
    }
    for (int k = 0; k < 3; ++k) { const double x = r.Range(-1.2, 1.2), z = r.Range(-kHalfV + .4, -kGapV - .4), wide = r.Range(.3, .6), deep = r.Range(.3, .6); Mark(p, k ? kStainScuff : kStainPatch, f.At(x, .001, z), {wide, 0, 0}, {0, 0, deep}, {0, 1, 0}, .7); }
    { const double x = r.Range(-1.0, 1.0), z = kGapV + r.Range(.5, 1.0); const V3 q = f.At(x, kHigh / 2 + .001, z); if (kHigh / 2 < Lid()) Mark(p, kStainOil, q, {.4, 0, 0}, {0, 0, .4}, {0, 1, 0}, .8); }
    // a pipe up the corner, the same all the way
    if (!(look & kWellTop)) { Writer q = W(p, Surface::Metal); Paint(q, {.34f, .10f, .07f}); Tube(q, f.At(kHalfU - .09, -.2, kHalfV - .09), f.At(kHalfU - .09, kHigh - .2, kHalfV - .09), .055, .055, 10); Tube(q, f.At(kHalfU - .09, .9, kHalfV - .09), f.At(kHalfU - .09, .96, kHalfV - .09), .072, .072, 10); }
    if (r.Chance(.35)) { const double x = r.Range(-1.3, 1.3), z = r.Range(-kHalfV + .3, -kGapV - .3), turn = r.Range(0, 6); const V3 q = f.At(x, .003, z); static const int c[] = {kSheetNews, kSheetCrumpled, kSheetReceipt, kSheetNote}; Leaflet(p, Lying(q.x, .003, q.z, turn), c[r.Int(4)], 0, {.70f, .67f, .60f}); }
    if (r.Chance(.22)) Bucket(p, [&] { Base q = OnSide(-1, 0, kGapV + .5); q.o = f.At(-kHalfU + .02, kHigh / 2, kGapV + .5); return q; }(), {.34f, .36f, .36f});
    if (look & kWellOut) Out();
  }
  /** Through the wall beside the lowest landing, and into daylight. */
  void Out() {
    constexpr double m = -(kHalfV + kGapV) / 2, l = 7.2;
    Writer c = W(p, Surface::ConcreteWall), fl = W(p, Surface::ConcreteFloor), u = W(p, Surface::ConcreteCeiling), g = W(p, Surface::Metal), s = W(p, Surface::TubeLens);
    Paint(c, {.62f, .62f, .58f});
    Paint(fl, {.60f, .59f, .54f});
    Paint(u, {.58f, .57f, .53f});
    const double u0 = kHalfU, u1 = kHalfU + l, a = m - .5, b = m + .5, h = 2.1;
    const V3 lf[4] = {f.At(u0, 0, a), f.At(u1, 0, a), f.At(u1, h, a), f.At(u0, h, a)};
    Face(c, lf, f.Dir(0, 0, 1), {u0, 0, u1, 0, u1, -h, u0, -h}, {1, 1, 1, 1});
    const V3 rt[4] = {f.At(u0, 0, b), f.At(u1, 0, b), f.At(u1, h, b), f.At(u0, h, b)};
    Face(c, rt, f.Dir(0, 0, -1), {u0 + 1.3, 1.1, u1 + 1.3, 1.1, u1 + 1.3, 1.1 - h, u0 + 1.3, 1.1 - h}, {1, 1, 1, 1}); // not the holes of the wall across from it
    const V3 fo[4] = {f.At(u0, 0, a), f.At(u1, 0, a), f.At(u1, 0, b), f.At(u0, 0, b)};
    Face(fl, fo, {0, 1, 0}, {u0, a, u1, a, u1, b, u0, b}, {1, 1, 1, 1});
    const V3 ce[4] = {f.At(u0, h, a), f.At(u1, h, a), f.At(u1, h, b), f.At(u0, h, b)};
    Face(u, ce, {0, -1, 0}, {u0, a, u1, a, u1, b, u0, b}, {1, 1, 1, 1});
    const V3 day[4] = {f.At(u1, 0, a), f.At(u1, 0, b), f.At(u1, h, b), f.At(u1, h, a)};
    Face(s, day, f.Dir(-1, 0, 0), {0, 0, 1, 0, 1, 1, 0, 1}, {1, 1, 1, 1});
    // its iron door stands wide open against the wall of the way
    Paint(g, {.24f, .30f, .34f});
    Block(g, f, u0 + .06, .01, b - .06, u0 + 1.02, 2.07, b - .015, true, true);
    Paint(g, {.36f, .37f, .35f});
    Block(g, f, u0 + .84, .92, b - .11, u0 + .90, 1.12, b - .06, true, true);
    // sand has blown in
    for (int k = 0; k < 6; ++k) { const V3 q = f.At(u1 - .4 - k * .9, .002, m + r.Range(-.2, .2)); Mark(p, k % 2 ? kStainPatch : kStainRing, q, f.Dir(.6, 0, 0), f.Dir(0, 0, .45), {0, 1, 0}, .5 - k * .06); }
  }
};

struct WellLamps { bool lit = true, warm = false, second = false; double power = 1, first = .5; };
WellLamps LampsOf(const Level& L, int well, int storey) {
  Rng r(Hash(L.seed, static_cast<uint32_t>(well * 20 + storey), 832));
  WellLamps o;
  o.lit = !r.Chance(.13) || (well == L.right && Mod(L.crook - storey) <= 4) || (well == L.startWell && storey == L.startStorey);
  o.warm = r.Chance(.25);
  o.second = r.Chance(.55);
  o.power = r.Range(.75, 1.2);
  o.first = r.Range(.3, .6);
  return o;
}

constexpr glow::V3 kCold{.86, 1.0, .93}, kWarm{1.0, .76, .46};
constexpr double kWellCandela = 1650, kTubeCandela = 1150;

glow::V3 G(V3 v) { return {v.x, v.y, v.z}; }
glow::V3 Tone(Tint t, double k = 1) { return {t.r * k, t.g * k, t.b * k}; }

void WellBlocks(const Level& L, int well, int storey, double up, glow::Field& out, bool open = false) {
  const Well& w = L.wells[well];
  const std::vector<yr::Upright> all = WellSolids(w, storey, false);
  const glow::V3 wall{.40, .40, .34}, stone{.42, .41, .37};
  int k = 0;
  for (yr::Upright u : all) {
    const int at = k++;
    if (std::min(u.hx, u.hz) < .03) continue; // rails and gratings let the light by
    if (open && at == 1) continue;
    u.y0 += up;
    u.y1 += up;
    out.Add(u, at < 3 ? wall : stone);
  }
  // the flights: a slab that leans, just behind what is seen from below, and the steps on it
  const P2 along = w.At(0, 1) - w.At(0, 0);
  for (const double s : {1.0, -1.0}) {
    const double y = up + (s > 0 ? 0 : kHigh / 2), lo = s > 0 ? -kHalfU : kGapU, hi = s > 0 ? -kGapU : kHalfU;
    const auto part = [&](double v0, double v1) { return plan::Poly{w.At(lo, s * v0), w.At(hi, s * v0), w.At(hi, s * v1), w.At(lo, s * v1)}; };
    out.Add(part(-kGapV, kGapV), y - .16, y, stone, along * (s * kRise / kTread), w.At(0, -s * kGapV));
    for (int step = 0; step < kSteps; ++step) out.Add(part(-kGapV + step * kTread, -kGapV + (step + 1) * kTread), y + step * kRise - .01, y + (step + 1) * kRise, stone);
  }
  const WellLamps l = LampsOf(L, well, storey);
  const Frame f(w.at.x, w.at.z, w.turn);
  if (l.lit) {
    glow::Source s;
    s.at = G(f.At(0, up + kHigh / 2 + 2.2, kHalfV - .34));
    s.power = (l.warm ? kWarm : kCold) * (kWellCandela * l.power);
    s.face = G(f.Dir(0, -.45, -.9));
    s.wide = .12;
    s.round = .3;
    s.reach = 11;
    out.lamps.push_back(s);
  }
  if (w.Opens(storey) && l.second) {
    glow::Source s;
    s.at = G(f.At(kDoorWide / 2 + .42, up + 2.42, -kHalfV + .34));
    s.power = kWarm * (kWellCandela * l.first);
    s.face = G(f.Dir(0, -.45, .9));
    s.wide = .10;
    s.round = .3;
    s.reach = 9;
    out.lamps.push_back(s);
  }
}

} // namespace

Piece BuildWellStorey(const Level& L, int well, int storey, int look) {
  Piece p;
  WellMaker m(L, well, storey, look, p);
  const WellLamps l = LampsOf(L, well, storey);
  m.Make(l.lit, l.warm, l.second);
  return p;
}

void StairsLight(const Level& L, glow::Field& out) {
  for (int s = 0; s < kStoreys; ++s) {
    const plan::Plan& m = L.storeys[static_cast<size_t>(s)].map;
    const double up = s * kHigh;
    const glow::Walls walls(m);
    for (size_t side = 0; side < m.sides.size(); ++side) {
      const plan::Side& w = m.sides[side];
      const plan::Shape& o = m.shapes[static_cast<size_t>(w.shape)];
      if (o.kind == Landing) continue;
      const Finish f = FinishOf(L, s, o.kind, Mid(o));
      const double half = f.wall == Surface::BrickWall ? .45 : .62;
      out.Add(walls.Of(side), up + (w.y0 > 0 ? w.y0 : -.1), up + w.y1 + .1, {(f.low.r + f.top.r) * .5 * half, (f.low.g + f.top.g) * .5 * half, (f.low.b + f.top.b) * .5 * half});
    }
    for (size_t k = 0; k < m.shapes.size(); ++k) {
      const plan::Shape& o = m.shapes[k];
      if (o.solid || o.kind == Landing) continue;
      const Finish f = FinishOf(L, s, o.kind, Mid(o));
      for (const plan::Poly& q : m.Showing(static_cast<int>(k))) { out.Add(q, up + o.height, up + o.height + .1, {.30, .29, .26}); out.Add(q, up - .1, up, Tone(f.floor, .62)); }
    }
    for (const plan::Prop& o : m.props) out.Add({o.x, o.z, o.turn, o.w * .43, o.d * .43, up, up + o.h * .94}, {.22, .21, .18}, true);
    for (const plan::Lamp& l : m.lamps) {
      const bool dying = Dying(m, l);
      if (l.power <= 0 && !dying) continue;
      glow::Source q;
      q.at = {l.x, up + l.y - .03, l.z};
      q.along = {std::cos(l.turn) * .55, 0, std::sin(l.turn) * .55};
      q.power = dying ? glow::V3{1, .60, .34} * (kTubeCandela * kDying) : (l.warm ? kWarm : kCold) * (kTubeCandela * l.power);
      q.round = .4;
      q.reach = dying ? 6 : 10 + 2.5 * std::max(0.0, l.power - 1);
      out.lamps.push_back(q);
    }
  }
  for (int w = 0; w < kWells; ++w) for (int s = -3; s < kStoreys + 3; ++s) WellBlocks(L, w, Mod(s), s * kHigh, out);
  out.Finish();
}

void StairsOutLight(const Level& L, int storey, glow::Field& out) {
  for (int s = 0; s < 3; ++s) WellBlocks(L, L.right, Mod(storey + s), s * kHigh, out, s == 0);
  const Well& w = L.wells[L.right];
  constexpr double m = -(kHalfV + kGapV) / 2, l = 7.2;
  const auto box = [&](double u0, double v0, double u1, double v1, double y0, double y1, glow::V3 t) { const P2 q = w.At((u0 + u1) / 2, (v0 + v1) / 2); out.Add({q.x, q.z, w.turn, (u1 - u0) / 2, (v1 - v0) / 2, y0, y1}, t); };
  box(kHalfU, m + .5, kHalfU + l, m + .6, 0, 2.2, {.5, .5, .46});
  box(kHalfU, m - .6, kHalfU + l, m - .5, 0, 2.2, {.5, .5, .46});
  box(kHalfU, m - .6, kHalfU + l, m + .6, -.1, 0, {.5, .5, .46});
  box(kHalfU, m - .6, kHalfU + l, m + .6, 2.1, 2.2, {.5, .5, .46});
  box(kHalfU, m + .5, kHalfU + .2, kHalfV, -.2, kHigh, {.4, .4, .34});
  box(kHalfU, -kHalfV, kHalfU + .2, m - .5, -.2, kHigh, {.4, .4, .34});
  box(kHalfU, m - .6, kHalfU + .2, m + .6, 2.1, kHigh, {.4, .4, .34});
  box(-kHalfU, -kHalfV, kHalfU, kHalfV, -.3, 0, {.36, .35, .32});
  const Frame f(w.at.x, w.at.z, w.turn);
  for (double y : {.6, 1.5}) { glow::Source s; s.at = G(f.At(kHalfU + l - .1, y, m)); s.power = glow::V3{.80, .93, 1.0} * 5200.0; s.face = G(f.Dir(-1, 0, 0)); s.wide = .4; s.round = .2; s.reach = 14; out.lamps.push_back(s); }
  out.Finish();
}

namespace { const Tint kCans[kCanLooks] = {{.30f, .36f, .30f}, {.46f, .20f, .12f}, {.52f, .44f, .22f}, {.22f, .30f, .40f}, {.60f, .58f, .52f}}; }
glow::V3 CanColour(uint32_t look) { const Tint t = kCans[look % kCanLooks]; return {t.r, t.g, t.b}; }
Piece BuildCan(uint32_t look) {
  Piece p;
  const Tint t = kCans[look % kCanLooks];
  Base b;
  b.o = {0, -.095, 0}; // about its middle
  Writer m = W(p, Surface::Metal), g = W(p, Surface::Gloss);
  Paint(m, {.50f, .51f, .49f});
  Lathe(m, b, {{0, .002}, {.076, 0}, {.080, .004}, {.080, .014}, {.0755, .019}}, 24);
  Paint(m, t);
  Lathe(m, b, {{.077, .012}, {.077, .164}}, 24); // both its ends lie in a ring
  Paint(m, {.50f, .51f, .49f});
  Lathe(m, b, {{.0755, .157}, {.082, .162}, {.082, .178}, {.074, .180}, {.066, .172}, {.064, .176}, {0, .177}}, 24); // the rim, and the lid pressed into it
  // paint that has stood in the groove round the lid, and run over the edge
  Paint(g, {.78f, .76f, .68f});
  {
    std::vector<V3> at;
    std::vector<double> thick;
    for (int k = 0; k <= 15; ++k) { const double a = look * .7 - .30 + k * .11; at.push_back(b.At(.0702 * std::cos(a), .1752, .0702 * std::sin(a))); thick.push_back(.0052 * std::sqrt(std::max(0.0, std::sin(kPi * k / 15) * (.8 + .2 * std::sin(3.7 * k + look))))); }
    thick.back() = 0;
    Winding(g, at, thick, 8);
  }
  for (int k = 0; k < 4; ++k) {
    const double a = look * .7 + k * .35, l = .02 + .022 * ((look >> k) & 3), h = .0026 + .0010 * ((look >> (k + 3)) & 3);
    const Base q = b.Turned(a);
    // over the rim and down its side, with a drop at its end
    const double end = .163 - l, way[13][3] = {{.0685, .1783, 0}, {.0700, .1785, .8}, {.0730, .1786, 1}, {.0785, .1787, 1}, {.0815, .1768, 1}, {.0825, .1715, 1}, {.0822, .1650, 1}, {.0800, .1595, 1}, {.0778, .1550, 1},
                                               {.0772, end + .004, 1}, {.0772, end, 1.3}, {.0772, end - 1.0 * h, 1.0}, {.0772, end - 1.45 * h, 0}};
    std::vector<V3> at;
    std::vector<double> thick;
    for (const auto& o : way) { at.push_back(q.At(o[0], o[1], 0)); thick.push_back(o[2] * h); }
    Winding(g, at, thick, 8);
  }
  // its handle hangs down
  Paint(m, {.30f, .30f, .29f});
  std::vector<V3> wire{b.At(-.0785, .150, 0)};
  for (int k = 0; k <= 16; ++k) { const double a = kPi * k / 16; wire.push_back(b.At(-.0835 * std::cos(a), .150 - .054 * std::sin(a), .0803 * std::sin(a))); } // and lies against its side
  wire.push_back(b.At(.0785, .150, 0));
  Winding(m, wire, std::vector<double>(wire.size(), .0021), 6);
  for (double e : {-1.0, 1.0}) Ball(m, b.At(e * .0790, .150, 0), .0062, 8, 4); // on two ears
  return p;
}

} // namespace mesh
} // namespace yr
