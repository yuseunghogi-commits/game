#include "Mesh/YRPipeMesh.h"

#include "Core/YRRng.h"
#include "YRCloth.h"
#include "YRPlantRoom.h"

namespace yr {
namespace mesh {

using namespace parts;
using pipes::Level;
using pipes::Look;
using plan::P2;
using plan::Poly;

namespace {

V3 Of(pipes::V3 q) { return {q.x, q.y, q.z}; }

// ------------------------------------------------------------------ paint
struct Finish { Tint low, top, floor; double band, water; Surface wall; };
Finish FinishOf(const Level& L, int zone, int kind) {
  static const Tint lows[] = {{.19f, .29f, .22f}, {.20f, .27f, .32f}, {.42f, .30f, .13f}, {.30f, .12f, .09f}, {.26f, .27f, .25f}, {.13f, .22f, .24f}};
  static const Tint tops[] = {{.70f, .68f, .56f}, {.64f, .67f, .60f}, {.72f, .64f, .47f}, {.62f, .62f, .58f}};
  const int own = zone >= 0 ? L.zones[static_cast<size_t>(zone)].kind : pipes::Tunnel;
  Rng r(Hash(L.seed, static_cast<uint32_t>(zone + 1), 211));
  Finish f{lows[r.Int(6)], tops[r.Int(4)], {.46f, .44f, .40f}, r.Chance(.75) ? 1.18 : 1.62, own == pipes::Tank ? 1.0 : own == pipes::Electric ? .1 : r.Range(.35, .85), Surface::PeelPaint};
  if (own == pipes::Brick) { f.wall = Surface::BrickWall; f.low = {.62f, .56f, .52f}; f.top = {.80f, .74f, .68f}; }
  switch (kind) {
    case pipes::Boiler: f.wall = Surface::BrickWall; f.low = {.40f, .36f, .33f}; f.top = {.58f, .54f, .50f}; f.floor = {.34f, .32f, .30f}; break;
    case pipes::Electric: f.low = {.36f, .38f, .37f}; f.top = {.66f, .67f, .62f}; f.water = 0; break;
    case pipes::Folded: f = {{.22f, .30f, .24f}, {.68f, .66f, .55f}, {.44f, .42f, .38f}, 1.18, .5, Surface::PeelPaint}; break;
    case pipes::WayOut: f.low = f.top = {.20f, .20f, .19f}; f.floor = {.16f, .16f, .15f}; f.wall = Surface::PeelPaint; f.water = 0; break;
    default: break;
  }
  return f;
}

// ------------------------------------------------------------------ floor, slab and walls
void Ground(Piece& p, const Level& L, int shape) {
  const plan::Shape& s = L.map.shapes[static_cast<size_t>(shape)];
  const Finish f = FinishOf(L, s.zone, s.kind);
  LayFlat(p, L.map, shape, s.kind == pipes::Folded, {Surface::ConcreteFloor, f.floor, static_cast<float>(f.water)}, {Surface::ConcreteCeiling, {.44f, .42f, .38f}, static_cast<float>(f.water * .8)});
}

void Upright(ChunkBuild& out, const Level& L, int side) {
  const plan::Side& s = L.map.sides[static_cast<size_t>(side)];
  const plan::Shape& open = L.map.shapes[static_cast<size_t>(s.shape)];
  const Finish f = FinishOf(L, open.zone, open.kind);
  const P2 e = plan::Unit(s.b - s.a);
  const double l = plan::Length(s.b - s.a);
  const int fold = open.kind == pipes::Folded ? FoldAt(L.map, s.a) : -1;
  double from = plan::Dot(s.a, e);
  if (fold >= 0) { const plan::Fold& o = L.map.folds[static_cast<size_t>(fold)]; const P2 a = plan::ToFold(o, s.a), b = plan::ToFold(o, s.b); from = plan::Dot(a, plan::Unit(b - a)); }
  Writer w = W(out.main, f.wall);
  const V3 n{s.n.x, 0, s.n.z};
  const auto part = [&](double y0, double y1, Tint t, float k0, float k1) {
    y0 = std::max(y0, s.y0);
    y1 = std::min(y1, s.y1);
    if (y1 - y0 < 1e-6) return;
    Paint(w, t);
    const V3 c[4] = {{s.a.x, y0, s.a.z}, {s.b.x, y0, s.b.z}, {s.b.x, y1, s.b.z}, {s.a.x, y1, s.a.z}};
    Face(w, c, n, {from, -y0, from + l, -y0, from + l, -y1, from, -y1}, {k0, k0, k1, k1});
  };
  const double head = std::max(open.height - .5, f.band + .04); // where it starts to darken towards the slab
  part(0, .32, f.low, .5f, .92f);
  part(.32, f.band, f.low, .92f, 1);
  if (f.wall == Surface::PeelPaint && open.kind != pipes::WayOut) part(f.band, f.band + .035, {.10f, .09f, .08f}, 1, 1); // the line between the two paints
  part(f.band + (f.wall == Surface::PeelPaint && open.kind != pipes::WayOut ? .035 : 0), head, f.top, 1, 1);
  part(head, open.height, f.top, 1, .62f);
  if (s.y0 > 0) return;
  WallSolid(out, L.map, s);
  // what has run down it
  if (l < 1.4 || open.kind == pipes::Folded || open.kind == pipes::Doorway || open.kind == pipes::WayOut) return;
  Rng r(Hash(L.seed, static_cast<uint32_t>(side), 212));
  for (double t = r.Range(.3, 5); t < l - .5; t += r.Range(1.2, 7)) {
    static const int cells[] = {kStainRun, kStainRustRun, kStainRustRun, kStainRun, kStainSoot, kStainPatch, kStainScuff};
    const int cell = cells[r.Int(7)];
    const double wide = std::min(r.Range(.2, .5), std::min(t, l - t)), tall = r.Range(.3, .9), top = cell == kStainScuff ? .9 : cell == kStainPatch ? r.Range(.8, 1.9) : r.Chance(.5) ? open.height - .02 : r.Range(1.2, 2.1);
    const P2 q = s.a + e * t;
    Mark(out.main, cell, {q.x, std::max(tall + .02, top - tall), q.z}, {e.x * wide, 0, e.z * wide}, {0, -tall, 0}, n, r.Range(.45, 1));
  }
}

// ------------------------------------------------------------------ pipes and wires
struct Metals { Surface s; Tint t; };
Metals MetalOf(Look k) {
  switch (k) {
    case Look::Lagging: return {Surface::PipeWrap, {.80f, .76f, .66f}};
    case Look::Foil: return {Surface::PipeWrap, {.52f, .53f, .52f}};
    case Look::Rust: return {Surface::RustMetal, {.90f, .86f, .82f}};
    case Look::Green: return {Surface::Metal, {.22f, .34f, .27f}};
    case Look::Dark: return {Surface::Metal, {.11f, .11f, .11f}};
    case Look::Red: return {Surface::Metal, {.42f, .085f, .06f}};
    default: return {Surface::Metal, {.46f, .48f, .47f}};
  }
}
int SidesOf(double r) { return r < .03 ? 5 : r < .06 ? 6 : r < .12 ? 8 : 10; }

/** A band round a pipe along d, `half` wide to either side of q, its edges turned in to the pipe. */
void Band(Writer& w, V3 q, V3 d, double half, double in, double out, int sides, double spin) {
  V3 a, c;
  Across(d, a, c, spin);
  const int n = RoundEnough(out, sides);
  const double rows[4][4] = {{in, -half, .5, -.87}, {out, -half + .002, .87, -.5}, {out, half - .002, .87, .5}, {in, half, .5, .87}}; // r, along; which way it faces
  for (const auto& o : rows) for (int k = 0; k <= n; ++k) {
    const double t = 2 * kPi * k / n;
    const V3 way = Add(Add(V3{0, 0, 0}, a, std::cos(t)), c, std::sin(t));
    w.Push(Add(Add(q, way, o[0]), d, o[1]), Add(Add(V3{0, 0, 0}, way, o[2]), d, o[3]), o[1], out * t);
  }
  w.Net(static_cast<size_t>(n) + 1, 4);
}
double LengthOf(const pipes::Pipe& i) { return std::sqrt(Dot(Sub(Of(i.b), Of(i.a)), Sub(Of(i.b), Of(i.a)))); }
/** Round one corner: where it is, which way one comes to it and goes on; how far before it and after it the elbow reaches. */
struct Corner { V3 q{0, 0, 0}, d{1, 0, 0}, e{0, 1, 0}; double t = 0, turn = 0; int on = -1; };
Corner CornerOf(const Level& L, const pipes::Pipe& i, bool end) {
  Corner c;
  c.on = end ? i.onB : i.onA;
  if (c.on < 0) return c;
  const pipes::Pipe& o = L.pipes[static_cast<size_t>(c.on)];
  c.q = Of(end ? i.b : i.a);
  const V3 far = Of(end ? i.a : i.b), oa = Of(o.a), ob = Of(o.b);
  const bool atB = Dot(Sub(ob, c.q), Sub(ob, c.q)) < Dot(Sub(oa, c.q), Sub(oa, c.q));
  c.d = Norm(Sub(c.q, far));
  c.e = Norm(Sub(atB ? oa : ob, c.q));
  c.turn = std::acos(std::clamp(Dot(c.d, c.e), -1.0, 1.0));
  // half of a length that bends at both its ends, nearly all of one that only comes out of a wall
  const auto Room = [](const pipes::Pipe& x, bool b) { const double l = LengthOf(x); return (b ? x.onA : x.onB) >= 0 ? l / 2 - .002 : l - .035; };
  const double half = std::tan(c.turn / 2), most = std::min(Room(i, end), Room(o, atB));
  c.t = c.turn < .02 || c.turn > 2.9 ? 0 : std::min(std::min(3 * i.r, 1.5 * i.r + .055) * half, most); // thick ones bend more sharply: round a corner there is not the room
  if (c.t < 1.04 * i.r * half) c.t = 0;
  return c;
}
/** A pipe led round a corner; `along`: how far its paint has come. */
void Elbow(Writer& w, const Corner& c, double r, double along) {
  const double R = c.t / std::tan(c.turn / 2);
  const V3 in = Norm(Add(c.e, c.d, -Dot(c.d, c.e))), m = Cross(c.d, in), from = Add(c.q, c.d, -c.t); // towards the middle of the bend; square to both
  const int around = RoundEnough(r, SidesOf(r)), n = std::max(3, static_cast<int>(std::ceil(c.turn / std::min(.3, 2 * std::acos(1 - .0008 / (R + r)))))); // as round as the pipe
  for (int k = 0; k <= n; ++k) {
    const double t = c.turn * k / n;
    const V3 out = Add(Add({0, 0, 0}, in, -std::cos(t)), c.d, std::sin(t)), at = Add(Add(Add(from, in, R), out, R), {0, 0, 0});
    for (int j = 0; j <= around; ++j) {
      const double q = 2 * kPi * j / around;
      const V3 o = Add(Add({0, 0, 0}, out, std::cos(q)), m, std::sin(q));
      w.Push(Add(at, o, r), o, along + R * t, r * q);
    }
  }
  w.Net(static_cast<size_t>(around) + 1, static_cast<size_t>(n) + 1);
}
/** Two plates bolted together, what seals them between; y of the frame along the pipe. */
double FlangeOf(double r) { return r * 1.45 + .016; }
void Flange(Writer& w, const Base& b, double r, bool blind) {
  const double R = FlangeOf(r), neck = r * .30 + .012;
  std::vector<Ring> o{{r, -.017 - neck}, {r * 1.10 + .002, -.020}, {R, -.016}, {R, -.0015}, {R - .005, 0}, {R, .0015}, {R, .016}};
  if (blind) { o.push_back({R - .003, .019}); o.push_back({0, .019}); } else { o.push_back({r * 1.10 + .002, .020}); o.push_back({r, .017 + neck}); }
  Lathe(w, b, o, 12);
  const int n = r < .05 ? 4 : r < .085 ? 6 : 8;
  const double size = std::min(.0125, .30 * (R - r)), ring = (R + r * 1.10) / 2 + .001;
  Bolts(w, b.On(0, blind ? .019 : .0165, 0), ring, n, size, size * .75);
  const Base back{b.At(0, -.0165, 0), b.x, b.Dir(0, -1, 0), b.Dir(0, 0, -1)};
  Bolts(w, back, ring, n, size, size * .75);
}
void PipePiece(Piece& p, const Level& L, const pipes::Pipe& i, int own = -1) {
  const Metals m = MetalOf(i.look);
  Writer w = W(p, m.s);
  const V3 a = Of(i.a), b = Of(i.b), d = Norm(Sub(b, a));
  const double l = LengthOf(i);
  // its paint and what it was wrapped in follow the folded passage it runs through, if any
  const int fold = FoldAt(L.map, {(i.a.x + i.b.x) / 2, (i.a.z + i.b.z) / 2});
  V3 o = a, e = d;
  double spin = 0;
  if (fold >= 0) {
    const plan::Fold& f = L.map.folds[static_cast<size_t>(fold)];
    const P2 q = plan::ToFold(f, {a.x, a.z}), t = plan::ToFold(f, {a.x + d.x, a.z + d.z}) - q;
    o = {std::round(q.x * 1000) / 1000, a.y, std::round(q.z * 1000) / 1000};
    e = {t.x, d.y, t.z};
    spin = f.turn;
  }
  const double along = Dot(o, e);
  const double shade = .86 + .28 * Hash01(o.x + o.y + 0.004, o.z + 0.004, 5u);
  Paint(w, m.t, shade);
  const int sides = SidesOf(i.r);
  const Corner ca = CornerOf(L, i, false), cb = CornerOf(L, i, true);
  Tube(w, Add(a, d, ca.t), Add(b, d, -cb.t), i.r, i.r, sides, along + ca.t, spin);
  const bool wrap = i.look == Look::Lagging || i.look == Look::Foil;
  for (int k = 0; k < 2; ++k) {
    const Corner& c = k ? cb : ca;
    if (c.t > 0) {
      if (own < c.on) { // whichever of the two comes first has the elbow
        Paint(w, m.t, shade);
        Elbow(w, c, i.r, k ? along + l - c.t : along + c.t);
        if (wrap) Paint(w, {.30f, .29f, .26f});
        for (double s : {-1.0, 1.0}) { // what joins it to the straight lengths: a socket, a weld, a band
          const V3 q = s < 0 ? Add(c.q, c.d, -c.t) : Add(c.q, c.e, c.t), way = s < 0 ? c.d : c.e;
          if (wrap) Band(w, q, way, .012, i.r - .003, i.r + .004, sides, spin);
          else if (i.r < .035) Band(w, q, way, .013, i.r - .002, i.r * 1.15 + .002, sides, spin);
          else Band(w, q, way, .006, i.r - .002, i.r + .0035, sides, spin);
        }
        Paint(w, m.t, shade);
      }
    } else if (i.r >= .012) {
      const V3 q = k ? b : a, out = k ? d : V3{-d.x, -d.y, -d.z};
      if (k ? i.bendB : i.bendA) Ball(w, q, i.r * 1.06, sides, 4, spin); else Disc(w, q, out, i.r, sides, spin);
    }
  }
  if (i.r < .035 || l < .9) return;
  // where two lengths are joined: a flange, or a band round the wrapping; not all pipes side by side at the same place
  const double every = wrap ? 1.8 : 5.4;
  const V3 beside = Add(o, e, -along);
  const double at0 = std::floor(along / every + 1e-6) * every - along - every * std::round(8 * Hash01(beside.x + beside.y + .013, beside.z + .013, 9u)) / 8;
  if (wrap) Paint(w, {.30f, .29f, .26f});
  const double clear = wrap ? .1234 : .1734;
  for (double t = at0 + every * .5; t < l - cb.t - clear; t += every) { // no round numbers: every folded passage has to decide alike
    if (t < ca.t + clear) continue;
    const V3 q = Add(a, d, t);
    if (wrap) { Band(w, q, d, .012, i.r - .003, i.r + .004, sides, spin); continue; }
    V3 s, u;
    Across(d, s, u, spin);
    Flange(w, Base{q, s, d, u}, i.r, false);
  }
}

void FittingPiece(Piece& p, const pipes::Fitting& f, double ceiling) {
  const V3 n{f.n.x, 0, f.n.z}, at = Of(f.at), s{-f.n.z, 0, f.n.x};
  const double spin = std::atan2(n.z, n.x);
  Writer w = W(p, Surface::Metal);
  if (f.kind == pipes::Fitting::Hanger) { // a strap round the pipe on a rod from the slab; n runs along the pipe
    Paint(w, {.24f, .24f, .23f});
    Band(w, at, n, .015, f.size - .003, f.size + .006, SidesOf(f.size), 0);
    const Base b{at, s, {0, 1, 0}, n};
    for (double e : {-.0085, .0085}) Bar(w, b, e - .003, f.size + .001, -.015, e + .003, f.size + .046, .015, true, 0); // its two ends, drawn together over the rod
    Bolt(w, b.At(.0115, f.size + .030, 0), s, .008, .007);
    Bolt(w, b.At(-.0115, f.size + .030, 0), {-s.x, 0, -s.z}, .008, .007);
    Tube(w, {at.x, at.y + f.size + .012, at.z}, {at.x, ceiling, at.z}, .005, .005, 6, 0, spin);
    Bar(w, Base{{at.x, ceiling, at.z}, s, {0, 1, 0}, n}, -.040, -.006, -.040, .040, 0, .040, false, 8);
    Bolt(w, {at.x, ceiling - .006, at.z}, {0, -1, 0}, .011, .009, spin);
    return;
  }
  if (f.kind == pipes::Fitting::Cap) { // a plate bolted over the end of a pipe; n runs along it
    Paint(w, {.26f, .26f, .25f});
    Flange(w, Base{at, s, n, {0, -1, 0}}, f.size, true);
    return;
  }
  const V3 axis = Add(at, n, -f.on);
  if (f.kind == pipes::Fitting::Wheel) { // a valve: its body in the pipe, a neck on it, a stem, a wheel
    const double r = f.on, R = FlangeOf(r), half = R * 1.05;
    const Base run{axis, n, s, Cross(n, s)}, up{axis, s, n, Cross(s, n)};
    Paint(w, {.30f, .31f, .30f});
    Lathe(w, run, {{r, -half - .040}, {r * 1.10 + .002, -half - .020}, {R, -half - .016}, {R, -half - .0015}, {R - .005, -half - .0015}, {R - .005, -half + .0015}, {R, -half + .0015}, {R, -half + .016}, {r * 1.25, -half + .022},
      {r * 1.45, -half * .30}, {r * 1.50, 0}, {r * 1.45, half * .30}, {r * 1.25, half - .022}, {R, half - .016}, {R, half - .0015}, {R - .005, half - .0015}, {R - .005, half + .0015}, {R, half + .0015}, {R, half + .016}, {r * 1.10 + .002, half + .020}, {r, half + .040}}, 12);
    // it may reach .14 m out from its pipe and no farther: people pass here
    const double neck = r * 1.62 + .012, cap = r * 1.12, wheel = neck + std::clamp(.112 - (neck - r), .040, .118), gland = std::min(1.0, (wheel - neck - .016) / .060);
    Lathe(w, up, {{r * .95, r}, {r * .85, neck - .016}, {cap, neck - .010}, {cap, neck}, {cap - .003, neck}, {cap - .003, neck + .002}, {cap, neck + .002}, {cap, neck + .012}, {r * .62, neck + .018}, {r * .44, neck + .018 + .026 * gland}, {r * .44, neck + .018 + .040 * gland}, {.012, neck + .020 + .040 * gland}}, 12);
    Paint(w, {.36f, .35f, .33f});
    const double size = std::min(.010, r * .16);
    Bolts(w, up.On(0, neck + .012, 0), r * .90, 6, size, size * .8);
    for (double e : {-1.0, 1.0}) Bolts(w, Base{run.At(0, e * (half + .0165), 0), run.x, run.Dir(0, e, 0), run.Dir(0, 0, e)}, (R + r * 1.10) / 2 + .001, r < .05 ? 4 : 6, size * 1.1, size * .8);
    Tube(w, up.At(0, neck + .015, 0), up.At(0, wheel + .013, 0), .0075, .0075, 10, 0, spin);
    Paint(w, {.50f, .06f, .04f});
    const Base m = up.On(0, wheel, 0);
    Hoop(w, m, f.size, .0085, 24, 8);
    Lathe(w, m, {{.0076, -.013}, {.021, -.012}, {.024, -.006}, {.024, .006}, {.021, .012}, {.0076, .013}}, 14);
    for (int k = 0; k < 5; ++k) { const double t = 2 * kPi * (k + .25) / 5; Tube(w, m.At(.018 * std::cos(t), .003, .018 * std::sin(t)), m.At(f.size * std::cos(t), 0, f.size * std::sin(t)), .0075, .0055, 8, 0, spin); }
    Paint(w, {.40f, .39f, .36f});
    Bolt(w, m.At(0, .013, 0), n, .0125, .009);
    return;
  }
  // a gauge on a bent stub: up from the pipe, so that what is hot does not get to it
  Paint(w, {.34f, .33f, .30f});
  const double r = f.size * .55, y = .040 + r;
  std::vector<V3> way{Add(at, n, -.006), Add(at, n, .012)};
  for (int k = 1; k <= 5; ++k) { const double t = kPi / 2 * k / 5; way.push_back(Add(Add(at, n, .012 + .022 * std::sin(t)), {0, 1, 0}, .022 * (1 - std::cos(t)))); }
  way.push_back(Add(Add(at, n, .034), {0, 1, 0}, y));
  Winding(w, way, std::vector<double>(way.size(), .0065), 8);
  Lathe(w, Base{at, s, n, Cross(s, n)}, {{.015, -.003}, {.015, .006}, {.0065, .010}}, 12);
  const Base dial{Add(Add(at, n, .064), {0, 1, 0}, y), s, {0, 1, 0}, n};
  Gauge(p, dial, r, .12 + .5 * Hash01(f.on * 9 + f.size, at.y, 7u), {.34f, .33f, .30f});
}

/** What holds a wire: five shapes, seen from below against the slab. `d`: the way the wire runs. */
void Bracket(Piece& p, int shape, V3 at, V3 d, double ceiling) {
  Writer w = W(p, Surface::Metal);
  Paint(w, {.66f, .66f, .62f});
  const V3 s = Norm(Cross(d, {0, 1, 0}));
  const auto On = [&](double u, double y) { return Add(Add(at, s, u), {0, 1, 0}, y); };
  const auto Bar = [&](double u0, double y0, double u1, double y1) { Tube(w, On(u0, y0), On(u1, y1), .0065, .0065, 4); };
  constexpr double k = .052;
  double top = k;
  switch (shape) {
    case 0: for (int i = 0; i < 8; ++i) Bar(k * std::cos(kPi * i / 4), k * std::sin(kPi * i / 4), k * std::cos(kPi * (i + 1) / 4), k * std::sin(kPi * (i + 1) / 4)); break; // a ring
    case 1: Bar(-k, -k, k, -k); Bar(k, -k, k, k); Bar(k, k, -k, k); Bar(-k, k, -k, -k); break;                         // a square
    case 2: Bar(-k * 1.15, -k * .8, k * 1.15, -k * .8); Bar(k * 1.15, -k * .8, 0, k * 1.2); Bar(0, k * 1.2, -k * 1.15, -k * .8); top = k * 1.2; break; // a triangle
    case 3: Bar(0, k, 0, -k); Bar(0, -k, k * 1.3, -k); Bar(k * 1.3, -k, k * 1.3, 0); break;                              // a hook
    default: Bar(-k * 1.6, -.016, k * 1.6, -.016); Bar(-k * 1.6, -.016, -k * 1.6, k * .6); Bar(k * 1.6, -.016, k * 1.6, k * .6); Bar(0, -.016, 0, k); break; // a rake
  }
  Tube(w, On(0, top), {at.x, ceiling, at.z}, .0045, .0045, 4);
}

void WirePiece(Piece& p, const Level& L, const pipes::Wire& w, int piece) {
  const V3 a = Of(w.at[static_cast<size_t>(piece)]), b = Of(w.at[static_cast<size_t>(piece) + 1]), d = Norm(Sub(b, a));
  const double l = std::sqrt(Dot(Sub(b, a), Sub(b, a)));
  Writer c = W(p, Surface::CarTrim);
  Paint(c, {.028f, .028f, .028f});
  Tube(c, Add(a, d, -.006), Add(b, d, .006), .0095, .0095, 5);
  if (l < .7 || std::abs(d.y) > .3) return;
  const int n = std::max(1, static_cast<int>(l / 1.7));
  for (int k = 0; k < n; ++k) { const V3 q = Add(a, d, l * (k + .5) / n); Bracket(p, w.bracket, q, d, std::max(q.y + .1, L.map.HeightAt({q.x, q.z}))); }
}

// ------------------------------------------------------------------ lamps
void Holder(Piece& p, const plan::Lamp& l, double top) {
  const Frame f(l.x, l.z, l.turn);
  Writer m = W(p, Surface::Metal);
  Paint(m, {.30f, .31f, .29f});
  Block(m, f, -.64, l.y + .045, -.045, .64, l.y + .10, .045, true, true);
  for (double s : {-1.0, 1.0}) Block(m, f, std::min(s * .61, s * .585), l.y - .03, -.02, std::max(s * .61, s * .585), l.y + .045, .02, false, true);
  for (double s : {-.42, .42}) Tube(m, f.At(s, l.y + .10, 0), f.At(s, top, 0), .006, .006, 4, 0, l.turn);
  // a guard of wire
  Paint(m, {.20f, .20f, .19f});
  for (double u = -.5; u <= .51; u += .25) { // hoops
    const double q[5][2] = {{-.06, .045}, {-.055, -.02}, {0, -.052}, {.055, -.02}, {.06, .045}};
    for (int k = 0; k < 4; ++k) Tube(m, f.At(u, l.y + q[k][1], q[k][0]), f.At(u, l.y + q[k + 1][1], q[k + 1][0]), .0025, .0025, 3, 0, l.turn);
  }
  for (double v : {-.056, .056}) Tube(m, f.At(-.55, l.y - .022, v), f.At(.55, l.y - .022, v), .0025, .0025, 3);
  Tube(m, f.At(-.55, l.y - .053, 0), f.At(.55, l.y - .053, 0), .0025, .0025, 3);
}
void LampPiece(ChunkBuild& out, const Level& L, int index, bool taken) {
  const plan::Lamp& l = L.map.lamps[static_cast<size_t>(index)];
  const Frame f(l.x, l.z, l.turn);
  Holder(out.main, l, L.map.HeightAt({l.x, l.z}));
  if (taken) return;
  Writer g = W(out.main, l.warm ? Surface::WarmTube : Surface::TubeLens);
  LensRef ref;
  ref.fixture = index;
  ref.first = static_cast<uint32_t>(g.b.Verts());
  Tube(g, f.At(-.585, l.y, 0), f.At(.585, l.y, 0), .017, .017, 8);
  ref.count = static_cast<uint32_t>(g.b.Verts()) - ref.first;
  (l.warm ? out.warm : out.cold).push_back(ref);
}

// ------------------------------------------------------------------ what stands about
/** A round door in a boiler's front, `b` at its middle and z out of the plate, hung on the side `hand` (-1, 1). */
void FireDoor(Piece& p, const Base& b, double r, double hand) {
  Writer m = W(p, Surface::Metal);
  const Base out = b.Tip(kPi / 2);
  Paint(m, {.22f, .22f, .21f});
  Lathe(m, out, {{r + .040, 0}, {r + .040, .020}, {r + .032, .028}, {r + .004, .028}}, 28);
  Paint(m, {.31f, .30f, .28f});
  Bolts(m, out.On(0, .028, 0), r + .020, 12, .0075, .006);
  Paint(m, {.15f, .15f, .145f});
  Lathe(m, out, {{r, .010}, {r, .046}, {r - .012, .058}, {r * .60, .074}, {r * .36, .078}}, 28); // a little domed
  for (double y : {-r * .44, r * .44}) Bar(m, b, std::min(hand * r * .16, hand * (r + .075)), y - .020, .052, std::max(hand * r * .16, hand * (r + .075)), y + .020, .088, false, 16);
  Paint(m, {.30f, .29f, .27f});
  Tube(m, b.At(hand * (r + .062), -r * .62, .070), b.At(hand * (r + .062), r * .62, .070), .013, .013, 8);
  for (double y : {-r * .62, r * .62}) Ball(m, b.At(hand * (r + .062), y, .070), .015, 8, 4);
  // what holds it shut: a lever over a catch
  Tube(m, b.At(-hand * r * .72, 0, .060), b.At(-hand * r * .72, 0, .104), .016, .014, 8);
  Bar(m, b, std::min(-hand * r * .66, -hand * (r + .055)), -.014, .094, std::max(-hand * r * .66, -hand * (r + .055)), .014, .112, false, 0);
  Bar(m, b, std::min(-hand * (r + .022), -hand * (r + .046)), -.034, .028, std::max(-hand * (r + .022), -hand * (r + .046)), .034, .092, false, 16);
  Tube(m, b.At(-hand * r * .72, -.012, .103), b.At(-hand * r * .72, -r * .62, .128), .010, .010, 8);
  Ball(m, b.At(-hand * r * .72, -r * .62, .128), .019, 10, 6);
  // the wheel that lets air in
  Paint(m, {.24f, .23f, .21f});
  Lathe(m, out, {{r * .38, .070}, {r * .38, .090}, {r * .35, .095}, {r * .10, .095}, {r * .10, .108}, {r * .06, .114}, {0, .115}}, 24);
  Paint(m, {.02f, .02f, .02f});
  for (int k = 0; k < 6; ++k) {
    const double t = kPi * (k + .5) / 3, c = std::cos(t), s = std::sin(t), a = r * .15, e = r * .31, u = r * .030, v = r * .062;
    m.Quad(b.At(c * a - s * u, s * a + c * u, .0955), b.At(c * a + s * u, s * a - c * u, .0955), b.At(c * e + s * v, s * e - c * v, .0955), b.At(c * e - s * v, s * e + c * v, .0955), b.z);
  }
}
/** Two cocks and the glass between them that shows how high the water stands; z out, `h` between the cocks. */
void WaterGlass(Piece& p, const Base& b, double h, double full) {
  Writer g = W(p, Surface::Gloss);
  Paint(g, kBrass, .80);
  for (double y : {-h / 2, h / 2}) {
    Tube(g, b.At(0, y, 0), b.At(0, y, .062), .011, .011, 8);
    Lathe(g, b.On(0, y, .062), {{0, -.026}, {.016, -.024}, {.019, 0}, {.016, .024}, {0, .026}}, 12);
    Tube(g, b.At(.014, y, .062), b.At(.052, y, .062), .006, .006, 6);
    Ball(g, b.At(.054, y, .062), .010, 8, 5);
  }
  const double foot = -h / 2 + .024, top = h / 2 - .024, at = foot + (top - foot) * full;
  Paint(g, {.20f, .24f, .22f});
  Tube(g, b.At(0, foot, .062), b.At(0, at, .062), .0075, .0075, 10);
  Paint(g, {.46f, .50f, .48f});
  Tube(g, b.At(0, at, .062), b.At(0, top, .062), .0075, .0075, 10);
}

void BoilerPiece(Piece& p, const plan::Prop& o, Rng& r) {
  const bool lie = o.w >= o.d;
  const Frame f(o.x, o.z, o.turn + (lie ? 0 : kPi / 2) + (r.Chance(.5) ? kPi : 0));
  const double l = std::max(o.w, o.d) / 2, wide = std::min(o.w, o.d) / 2, rad = std::min(wide - .06, (o.h - .22) / 2), y = .2 + rad;
  const bool wrapped = r.Chance(.55);
  Writer shell = W(p, wrapped ? Surface::PipeWrap : Surface::RustMetal), steel = W(p, Surface::Metal);
  const Base axis{f.At(0, y, 0), f.Dir(0, 0, 1), f.Dir(1, 0, 0), f.Dir(0, 1, 0)}; // y along it, to its back
  const double front = -l + .16, dish = rad * .20, back = l - .05 - dish;
  Paint(shell, wrapped ? Tint{.60f, .58f, .50f} : Tint{.8f, .76f, .74f});
  Lathe(shell, axis, {{rad, front + .10}, {rad, back}, {rad * .985, back + dish * .30}, {rad * .90, back + dish * .62}, {rad * .68, back + dish * .86}, {rad * .36, back + dish * .97}, {0, back + dish}}, 20); // its back is dished
  Paint(steel, {.17f, .17f, .165f});
  if (wrapped) {
    for (double u = front + .34; u < back - .1; u += .85) {
      Lathe(steel, axis.On(0, u, 0), {{rad - .004, -.020}, {rad + .008, -.017}, {rad + .008, .017}, {rad - .004, .020}}, 20);
      Bar(steel, Base{axis.At(0, u, 0), f.Dir(1, 0, 0), f.Dir(0, 0, 1), f.Dir(0, -1, 0)}.On(0, rad, 0), -.024, -.030, -.024, .024, .030, .024, false, 0); // where it is drawn tight
    }
  } else { // plates, riveted over one another
    Writer plate = W(p, Surface::RustMetal);
    Paint(plate, {.70f, .66f, .64f});
    const int seams = std::max(2, static_cast<int>(std::lround((back - front - .3) / 1.05))), studs = static_cast<int>(2 * kPi * rad / .115);
    for (int k = 0; k <= seams; ++k) {
      const double u = front + .30 + (back - .06 - front - .30) * k / seams;
      Lathe(plate, axis.On(0, u, 0), {{rad - .003, -.066}, {rad + .009, -.063}, {rad + .009, .063}, {rad - .003, .066}}, 20);
      for (double e : {-.034, .034}) Rivets(plate, axis.On(0, u + e, 0), rad + .009, studs, .013, e > 0 ? kPi / studs : 0);
    }
  }
  for (double u : {-l * .55, l * .55}) {
    Block(steel, f, u - .10, .05, -rad * .78, u + .10, y - rad * .55, rad * .78);
    Block(steel, f, u - .16, 0, -rad * .86, u + .16, .05, rad * .86);
  }
  // a way in at the back
  Paint(steel, {.21f, .20f, .19f});
  const Base rear = axis.On(0, back + dish * .93, 0);
  const double hole = std::min(.24, rad * .30);
  Lathe(steel, rear, {{hole, -.02}, {hole, .030}, {hole - .010, .038}, {hole * .55, .038}, {hole * .45, .050}, {0, .052}}, 28);
  Paint(steel, {.33f, .32f, .30f});
  Bolts(steel, rear.On(0, .038, 0), hole * .80, 10, .011, .010);
  // its front: a plate, two fire doors, instruments
  const Base face{f.At(front, y, 0), f.Dir(0, 0, 1), {0, 1, 0}, f.Dir(-1, 0, 0)}; // seen from before it: x to the right, z out
  const Base out = face.Tip(kPi / 2);
  Paint(steel, {.17f, .17f, .165f});
  Lathe(steel, out, {{rad - .006, -.13}, {rad + .050, -.13}, {rad + .050, -.012}, {rad + .040, 0}, {0, 0}}, 20);
  Paint(steel, {.30f, .29f, .27f});
  Bolts(steel, out, rad + .012, std::max(16, static_cast<int>(2 * kPi * rad / .20)), .012, .010);
  for (double e : {-1.0, 1.0}) FireDoor(p, face.On(e * rad * .42, -rad * .20, 0), rad * .30, e);
  Rng own(o.look ^ 0x51u);
  const double steam = own.Chance(.7) ? .04 : own.Range(.2, .6), high = rad * .56;
  for (double e : {-1.0, 1.0}) {
    const Base dial = face.On(e * .30, high, .062);
    Paint(steel, {.36f, .35f, .32f});
    Tube(steel, dial.At(0, 0, -.062), dial.At(0, 0, -.020), .014, .014, 8);
    Gauge(p, dial, .078, e < 0 ? steam : steam * .8 + .03, kBrass);
  }
  WaterGlass(p, face.On(rad * .72, rad * .34, 0), std::min(.34, rad * .36), own.Range(.3, .8));
  // the box that minded the fire
  Writer red = W(p, Surface::Metal);
  Paint(red, {.40f, .07f, .05f});
  Soft(red, face, -.150, rad * .36, 0, .150, rad * .36 + .22, .085, .006);
  Paint(red, {.62f, .60f, .54f});
  Bar(red, face, -.095, rad * .36 + .145, .085, .095, rad * .36 + .190, .0865, false, 16);
  Writer knob = W(p, Surface::Gloss);
  for (int k = 0; k < 3; ++k) {
    Paint(knob, k == 0 ? Tint{.30f, .04f, .03f} : k == 1 ? Tint{.05f, .16f, .06f} : Tint{.06f, .06f, .06f});
    Lathe(knob, face.On(-.085 + .085 * k, rad * .36 + .075, .085).Tip(kPi / 2), {{.017, 0}, {.017, .006}, {.012, .008}, {.012, .016}, {.009, .019}, {0, .020}}, 14);
  }
  Paint(steel, {.36f, .35f, .32f});
  Tube(steel, face.At(0, rad * .36, .040), face.At(0, -rad * .46, .040), .011, .011, 8);
  for (double t : {.10, .62}) Bar(steel, face, -.020, rad * (.36 - .82 * t) - .010, 0, .020, rad * (.36 - .82 * t) + .010, .054, false, 16);
}

void TankPiece(Piece& p, const plan::Prop& o, Rng& r) {
  const Frame f(o.x, o.z, o.turn);
  const double rad = o.w / 2 - .04, high = o.h, dome = std::min(.4, rad * .35), foot = .24;
  const int look = r.Int(3);
  Writer w = W(p, look == 0 ? Surface::RustMetal : look == 1 ? Surface::PipeWrap : Surface::Metal), steel = W(p, Surface::Metal);
  const Tint own = look == 0 ? Tint{.85f, .8f, .78f} : look == 1 ? Tint{.70f, .68f, .60f} : Tint{.26f, .36f, .30f};
  Paint(w, own);
  const Base axis{f.At(0, 0, 0), f.Dir(1, 0, 0), {0, 1, 0}, f.Dir(0, 0, 1)};
  std::vector<Ring> skin; // both its ends are dished
  constexpr int bends = 7;
  for (int k = 0; k <= bends; ++k) { const double t = kPi / 2 * k / bends; skin.push_back({rad * std::sin(t), foot + dome * .45 * (1 - std::cos(t))}); }
  for (int k = 0; k <= bends; ++k) { const double t = kPi / 2 * k / bends; skin.push_back({rad * std::cos(t), high - dome + dome * std::sin(t)}); }
  skin.back().r = 0;
  Lathe(w, axis, skin, rad > 1.2 ? 26 : 20);
  Paint(steel, {.15f, .15f, .145f});
  const double low = foot + dome * .45 + .06, top = high - dome - .06;
  const int rows = std::max(1, static_cast<int>(std::lround((top - low) / .75)));
  for (int k = 0; k <= rows; ++k) {
    const double y = low + (top - low) * k / rows;
    if (look == 1) { Lathe(steel, axis.On(0, y, 0), {{rad - .004, -.020}, {rad + .008, -.017}, {rad + .008, .017}, {rad - .004, .020}}, 20); continue; }
    Paint(w, own, .88); // plates over one another
    Lathe(w, axis.On(0, y, 0), {{rad - .003, -.050}, {rad + .008, -.047}, {rad + .008, .047}, {rad - .003, .050}}, 20);
    const int studs = static_cast<int>(2 * kPi * rad / .13);
    Rivets(w, axis.On(0, y, 0), rad + .008, studs, .012);
  }
  // four legs on plates
  for (int k = 0; k < 4; ++k) {
    const double t = kPi * (k + .5) / 2, c = std::cos(t) * rad * .80, s = std::sin(t) * rad * .80;
    Tube(steel, f.At(c, .02, s), f.At(c, low, s), .055, .055, 12);
    Lathe(steel, axis.On(c, 0, s), {{.125, 0}, {.125, .016}, {.120, .020}, {.055, .020}}, 16);
    Bolts(steel, axis.On(c, .020, s), .093, 4, .011, .012);
  }
  // a manhole and a level glass on the side one is likely to see
  const double t = r.Int(4) * kPi / 2;
  const V3 out = f.Dir(std::cos(t), 0, std::sin(t)), side = Norm(Cross({0, 1, 0}, out));
  const auto Round = [&](double turn, double y) { const double c = std::cos(turn), s = std::sin(turn); const V3 n = Norm(Add({out.x * c, 0, out.z * c}, side, s)); return Base{{o.x + n.x * rad, y, o.z + n.z * rad}, Norm(Cross({0, 1, 0}, n)), {0, 1, 0}, n}; };
  if (rad > .7) {
    const Base door = Round(0, 1.0).Tip(kPi / 2);
    Paint(steel, {.24f, .24f, .22f});
    Lathe(steel, door, {{.235, -.05}, {.235, .014}, {.300, .014}, {.300, .036}, {.296, .040}, {.300, .044}, {.300, .064}, {.292, .070}, {.120, .070}, {.060, .076}, {0, .077}}, 28);
    Paint(steel, {.34f, .33f, .31f});
    Bolts(steel, door.On(0, .070, 0), .268, 16, .0125, .014);
    for (double e : {-.075, .075}) Tube(steel, door.At(e, .072, 0), door.At(e, .112, 0), .009, .009, 8);
    Tube(steel, door.At(-.084, .112, 0), door.At(.084, .112, 0), .009, .009, 8);
  }
  WaterGlass(p, Round(.62, 1.32), .62, r.Range(.15, .8));
  Gauge(p, Round(-.58, 1.52).On(0, 0, .055), .070, r.Range(0, .5), {.30f, .30f, .29f});
  Paint(steel, {.30f, .29f, .27f});
  { const Base g = Round(-.58, 1.52); Tube(steel, g.At(0, 0, -.01), g.At(0, 0, .035), .012, .012, 8); }
}

void PumpPiece(Piece& p, const plan::Prop& o, Rng& r) {
  const Frame f(o.x, o.z, o.turn);
  const double u = o.w / 2, v = o.d / 2, y = .38, R = .165;
  Writer m = W(p, Surface::Metal);
  const Base up{f.At(0, 0, 0), f.Dir(1, 0, 0), {0, 1, 0}, f.Dir(0, 0, 1)}, axis{f.At(0, y, 0), f.Dir(0, 0, 1), f.Dir(1, 0, 0), f.Dir(0, 1, 0)}; // y of the other along its shaft
  Paint(m, {.19f, .19f, .18f});
  Bar(m, up, -u, 0, -v, u, .12, v, false, 4);
  const Tint paint = r.Chance(.5) ? Tint{.14f, .27f, .33f} : Tint{.19f, .30f, .21f};
  // the motor: ribs between two ends, a cowl over its fan
  const double m0 = -.02, m1 = u - .06, back = m1 - .11;
  Paint(m, paint);
  Lathe(m, axis, {{.040, m0 - .050}, {.118, m0 - .044}, {R - .012, m0 - .018}, {R, m0}, {R, m0 + .030}, {R - .016, m0 + .032}, {R - .016, back}}, 24);
  for (int k = 0; k < 26; ++k) {
    const double t = 2 * kPi * (k + .5) / 26;
    if (std::cos(t - kPi / 2) > .90) continue; // the box is there
    const Base rib{axis.At((R - .018) * std::cos(t), 0, (R - .018) * std::sin(t)), axis.Dir(-std::sin(t), 0, std::cos(t)), axis.Dir(std::cos(t), 0, std::sin(t)), axis.y};
    Bar(m, rib, -.0028, 0, m0 + .030, .0028, .018, back + .002, false, 4 | 16 | 32);
  }
  Lathe(m, axis, {{R - .014, back}, {R + .008, back + .002}, {R + .008, m1 - .018}, {R - .010, m1}, {0, m1}}, 24);
  Paint(m, {.03f, .03f, .03f});
  for (int k = 0; k < 10; ++k) {
    const double t = 2 * kPi * k / 10, c = std::cos(t), s = std::sin(t);
    const auto At = [&](double q, double w) { return axis.At(c * q - s * w, m1 + .0006, s * q + c * w); };
    m.Quad(At(.045, -.006), At(.045, .006), At(.130, .013), At(.130, -.013), axis.y);
  }
  Paint(m, paint, .92);
  for (double x : {m0 + .05, back - .05}) for (double z : {-.115, .115}) { Bar(m, up, x - .022, .12, z - .030, x + .022, y - R * .72, z + .030, true, 4 | 8); Bar(m, up, x - .032, .12, z - .045, x + .032, .134, z + .045, false, 4); }
  Soft(m, up, .10, y + R - .035, -.062, .27, y + R + .055, .062, .006);
  Writer wire = W(p, Surface::CarTrim);
  Paint(wire, {.03f, .03f, .03f});
  { std::vector<V3> way; for (int k = 0; k <= 10; ++k) { const double t = k / 10.0; way.push_back(up.At(.27 + .075 * std::sin(kPi * t), (y + R + .01) * (1 - t) + .13 * t, .02 + .16 * t)); } Winding(wire, way, std::vector<double>(way.size(), .0075), 8); }
  // the shaft and what couples it
  Paint(m, {.36f, .35f, .32f});
  Tube(m, axis.At(0, -.20, 0), axis.At(0, m0 - .045, 0), .020, .020, 12);
  Paint(m, {.14f, .14f, .135f});
  Lathe(m, axis, {{.020, -.150}, {.056, -.148}, {.056, -.118}, {.050, -.116}, {.050, -.108}, {.056, -.106}, {.056, -.078}, {.020, -.076}}, 18);
  // the pump: a snail, its neck in front
  Paint(m, paint, .8);
  Lathe(m, axis, {{.058, -.455}, {.058, -.400}, {.110, -.392}, {.176, -.376}, {.212, -.345}, {.222, -.310}, {.212, -.275}, {.176, -.244}, {.110, -.228}, {.062, -.222}, {.058, -.190}, {.021, -.188}}, 28);
  Bar(m, up, -.39, .12, -.13, -.23, .24, .13, false, 4 | 8);
  Paint(m, {.36f, .35f, .32f});
  Bolts(m, Base{axis.At(0, -.244, 0), axis.x, axis.y, axis.z}, .176, 8, .010, .009);
  for (double x : {-u + .05, u - .05}) for (double z : {-v + .05, v - .05}) Bolt(m, up.At(x, .12, z), {0, 1, 0}, .013, .012);
  Paint(m, paint, .8);
  // what comes in from the floor, and the neck what leaves goes up by
  std::vector<V3> in;
  for (int k = 0; k <= 7; ++k) { const double t = kPi / 2 * k / 7; in.push_back(axis.At(0, -.455 - .058 * std::sin(t), -.058 * (1 - std::cos(t)))); }
  in.push_back(up.At(-.513, .12, 0));
  Winding(m, in, std::vector<double>(in.size(), .036), 14);
  Lathe(m, axis, {{.040, -.470}, {.074, -.468}, {.074, -.4555}, {.070, -.4555}, {.070, -.4535}, {.074, -.4535}, {.074, -.440}, {.058, -.438}}, 18);
  Tube(m, up.At(-o.w * .3, y + .10, 0), up.At(-o.w * .3, .60, 0), .058, .052, 14);
  Flange(m, up.On(-o.w * .3, .62, 0), .050, false);
}

void CabinetPiece(Piece& p, const plan::Prop& o, Rng& r) {
  const Frame f(o.x, o.z, o.turn); // its front looks along -v
  const double u = o.w / 2, v = o.d / 2;
  Writer m = W(p, Surface::Metal);
  static const Tint paints[] = {{.36f, .39f, .37f}, {.42f, .41f, .36f}, {.24f, .30f, .33f}};
  const Tint t = paints[r.Int(3)];
  Paint(m, {.08f, .08f, .08f});
  Block(m, f, -u + .02, 0, -v + .03, u - .02, .09, v, false);
  Paint(m, t);
  Block(m, f, -u, .09, -v, u, o.h, v);
  const bool twin = o.w > .75;
  for (int k = 0; k < (twin ? 2 : 1); ++k) {
    const double a = twin && k ? .008 : -u + .02, b = twin && !k ? -.008 : u - .02;
    Paint(m, t, .9);
    Block(m, f, a, .12, -v - .014, b, o.h - .03, -v);
    Paint(m, {.05f, .05f, .05f});
    for (double y = .22; y < .42; y += .04) Block(m, f, a + .06, y, -v - .016, b - .06, y + .014, -v - .012, true, true); // louvres
    const double h = twin && !k ? b - .05 : a + .05;
    Block(m, f, h - .012, 1.0, -v - .045, h + .012, 1.14, -v - .012, true, true);
    if (r.Chance(.6)) { Paint(m, {.62f, .47f, .05f}); Block(m, f, (a + b) / 2 - .06, 1.5, -v - .017, (a + b) / 2 + .06, 1.62, -v - .012, true, true); }
  }
}

void ShelfPiece(Piece& p, const plan::Prop& o, Rng& r) {
  const Frame f(o.x, o.z, o.turn + (o.w >= o.d ? 0 : kPi / 2));
  const double u = std::max(o.w, o.d) / 2, v = std::min(o.w, o.d) / 2;
  Writer m = W(p, Surface::RustMetal), t = W(p, Surface::Timber), k = W(p, Surface::Metal);
  Paint(m, {.62f, .60f, .58f});
  for (double a : {-u + .02, u - .02}) for (double b : {-v + .02, v - .02}) Block(m, f, a - .02, 0, b - .02, a + .02, o.h, b + .02);
  for (double y : {.14, .70, 1.26, 1.82}) {
    Block(m, f, -u, y - .02, -v, u, y + .01, v, true, true);
    // what was left on it
    for (double a = -u + r.Range(.05, .3); a < u - .2;) {
      const double wide = r.Range(.16, .42);
      if (a + wide > u - .04) break;
      const double deep = r.Range(.2, v * 2 - .08), high = r.Range(.10, y > 1.5 ? .22 : .40), at = r.Range(-v + .03 + deep / 2, v - .03 - deep / 2);
      const int what = r.Int(6);
      if (what == 0) { Paint(k, {.22f, .24f, .25f}); Tube(k, f.At(a + wide / 2, y + .01, at), f.At(a + wide / 2, y + .01 + high, at), wide * .42, wide * .42, 10); Disc(k, f.At(a + wide / 2, y + .01 + high, at), {0, 1, 0}, wide * .42, 10); }
      else if (what < 4) { Paint(t, {.62f, .52f, .40f}, r.Range(.5, .95)); Block(t, f, a, y + .01, at - deep / 2, a + wide, y + .01 + high, at + deep / 2); }
      else if (what == 4) { Paint(k, {.30f, .28f, .20f}, r.Range(.5, 1)); Block(k, f, a, y + .01, at - deep / 2, a + wide, y + .01 + high * .6, at + deep / 2); }
      a += wide + r.Range(.02, .4);
    }
  }
}

void BarrelPiece(Piece& p, const plan::Prop& o, Rng& r) {
  const Frame f(o.x, o.z, o.turn);
  const int look = r.Int(3);
  Writer w = W(p, look == 0 ? Surface::RustMetal : Surface::Metal);
  Paint(w, look == 0 ? Tint{.8f, .76f, .74f} : look == 1 ? Tint{.09f, .19f, .27f} : Tint{.12f, .12f, .12f});
  const double rad = o.w / 2 - .015;
  Tube(w, f.At(0, 0, 0), f.At(0, o.h - .02, 0), rad, rad, 16);
  Disc(w, f.At(0, o.h - .035, 0), {0, 1, 0}, rad, 16);
  const Base axis{f.At(0, 0, 0), f.Dir(1, 0, 0), {0, 1, 0}, f.Dir(0, 0, 1)};
  for (double y : {.02, o.h * .34, o.h * .66}) Lathe(w, axis.On(0, y, 0), {{rad - .003, -.016}, {rad + .010, -.006}, {rad + .010, .006}, {rad - .003, .016}}, 16);
  Lathe(w, axis.On(0, o.h - .02, 0), {{rad - .003, -.016}, {rad + .010, -.008}, {rad + .012, .010}, {rad + .006, .016}, {rad - .004, .010}, {rad - .008, -.015}}, 16); // the rim, and down inside it to the lid
  Paint(w, look == 0 ? Tint{.62f, .58f, .56f} : Tint{.30f, .29f, .27f});
  const double t = r.Range(0, 6), c = std::cos(t) * rad * .70, e = std::sin(t) * rad * .70; // two bungs in it
  Lathe(w, axis.On(c, o.h - .035, e), {{.040, 0}, {.040, .006}, {.034, .010}, {.034, .016}, {.028, .018}, {.025, .010}, {0, .010}}, 16);
  Lathe(w, axis.On(-c, o.h - .035, -e), {{.022, 0}, {.022, .006}, {.017, .012}, {.013, .007}, {0, .007}}, 12);
}

void CratePiece(Piece& p, const plan::Prop& o, Rng& r) {
  const Frame f(o.x, o.z, o.turn);
  Writer t = W(p, Surface::Timber);
  const double u = o.w / 2 - .02, v = o.d / 2 - .02, k = r.Range(.55, .9);
  Paint(t, {.95f, .88f, .78f}, k);
  Block(t, f, -u, .02, -v, u, o.h - .02, v);
  Paint(t, {1, .93f, .84f}, k);
  for (double a : {-u + .035, u - .035}) for (double b : {-v, v}) Block(t, f, a - .035, 0, b - .02, a + .035, o.h, b + .02);
  for (double y : {.05, o.h - .05}) for (double b : {-v, v}) Block(t, f, -u, y - .035, b - .018, u, y + .035, b + .018, true, true);
}

// ------------------------------------------------------------------ what people left here
constexpr Tint kDeal{.46f, .36f, .25f};

void BenchPiece(Stock& k) {
  Writer t = k.Of(Surface::Timber, {.78f, .68f, .54f}), m = k.Of(Surface::Metal, {.17f, .24f, .22f}), g = k.Of(Surface::Metal, {.42f, .42f, .40f});
  const double h = k.o.h, u = k.u, v = k.v;
  Bar(t, k.b, -u, h - .06, -v, u, h, v, false, 0);
  for (double x : {-u + .06, u - .06}) for (double z : {-v + .06, v - .06}) Bar(t, k.b, x - .04, 0, z - .04, x + .04, h - .06, z + .04, true, 4 | 8);
  Bar(t, k.b, -u + .10, .20, -v + .06, u - .10, .23, v - .04, false, 0);
  Bar(t, k.b, -u + .10, h - .16, -v + .04, u - .10, h - .06, -v + .065, false, 8);
  // a vice at one end
  const double x = k.r.Chance(.5) ? -u + .24 : u - .24;
  Bar(m, k.b, x - .07, h, -v + .03, x + .07, h + .05, -v + .20, false, 4);
  Bar(m, k.b, x - .06, h + .05, -v + .10, x + .06, h + .15, -v + .15, false, 4);
  Bar(m, k.b, x - .06, h + .02, -v - .03, x + .06, h + .15, -v + .02, false, 0);
  Tube(g, k.b.At(x, h + .07, -v - .10), k.b.At(x, h + .07, -v + .10), .012, .012, 8);
  Tube(g, k.b.At(x - .09, h + .07, -v - .09), k.b.At(x + .09, h + .07, -v - .09), .006, .006, 6);
  Clutter(k.p, k.Fore(0, h, v - .14), -u + .42, u - .42, .22, .55, k.r);
  Clutter(k.p, k.Fore(0, .23, 0), -u + .16, u - .16, .30, .5, k.r);
  if (k.r.Chance(.6)) { const double lie = k.r.Range(-.4, .4); Leaflet(k.p, k.b.On(lie, h + .003, -.08).Tip(-kPi / 2), k.r.Chance(.5) ? kSheetPlan : kSheetNote, .34); }
}
void LockerPiece(Stock& k) {
  static const Tint paints[] = {{.30f, .37f, .36f}, {.40f, .39f, .33f}, {.22f, .29f, .35f}};
  const Tint t = paints[k.r.Int(3)];
  const bool gone = k.r.Chance(.35);
  const double h = k.o.h, u = k.u, v = k.v;
  Writer m = k.Of(Surface::Metal, t), d = k.Of(Surface::Metal, t, .35), e = k.Of(Surface::Metal, {.05f, .05f, .05f});
  Bar(e, k.b, -u + .02, 0, -v + .03, u - .02, .08, v, false, 4 | 8);
  Bar(m, k.b, -u, .08, v - .012, u, h, v, true, 0);
  for (double x : {-u, -.006, u - .012}) Bar(m, k.b, x, .08, -v + .015, x + .012, h, v, true, 4);
  for (double y : {.08, h - .012}) Bar(m, k.b, -u, y, -v + .015, u, y + .012, v, false, 0);
  for (int side = 0; side < 2; ++side) {
    const double a = side ? .008 : -u + .008, b = side ? u - .008 : -.008, x = (a + b) / 2;
    if (gone && side == 0) { // its door is gone
      Bar(d, k.b, a, h - .34, -v + .04, b, h - .325, v - .02, false, 0);
      Clutter(k.p, k.Fore(x, h - .325, 0), a - x + .02, b - x - .02, .26, .5, k.r);
      Writer c = k.Of(Surface::Cloth, {.17f, .22f, .28f});
      Soft(c, k.b, x - .13, .62, -.03, x + .13, h - .42, .10, .04);
      continue;
    }
    Bar(m, k.b, a, .10, -v, b, h - .02, -v + .014, true, 0);
    for (double y : {h - .22, h - .26, h - .30, .24, .28, .32}) Bar(e, k.b, x - .09, y, -v - .001, x + .09, y + .012, -v + .002, false, 63 & ~16);
    Bar(e, k.b, (side ? a + .03 : b - .055), h * .55, -v - .018, (side ? a + .055 : b - .03), h * .55 + .10, -v, true, 0);
    if (k.r.Chance(.35)) Leaflet(k.p, k.Fore(x, h * .74, -v - .002), k.r.Chance(.5) ? kSheetPostcard : kSheetPhoto, .16);
  }
  if (k.r.Chance(.5)) Clutter(k.p, k.Fore(0, h, 0), -u + .05, u - .05, .30, .5, k.r);
}
void SpoolPiece(Stock& k) {
  Writer t = k.Of(Surface::Timber, {.80f, .70f, .55f}, k.r.Range(.7, 1)), c = k.Of(Surface::CarTrim, {.035f, .035f, .037f}), m = k.Of(Surface::Metal, {.2f, .2f, .19f});
  const double h = k.o.h, r = k.u - .02;
  const bool full = k.r.Chance(.6);
  for (double y : {.0, h - .045}) { Lathe(t, k.b.On(0, y, 0), {{r - .01, 0}, {r, .008}, {r, .037}, {r - .01, .045}, {0, .045}}, 22); }
  Disc(t, k.b.At(0, h - .045, 0), {0, -1, 0}, r - .01, 22);
  if (full) for (int i = 0; i < 8; ++i) { const double y0 = .045 + (h - .09) * i / 8, y1 = .045 + (h - .09) * (i + 1) / 8, y = (y0 + y1) / 2; Lathe(c, k.b.On(0, 0, 0), {{r * .66, y0}, {r * .71, y}, {r * .66, y1}}, 18); }
  else Lathe(t, k.b, {{r * .42, .045}, {r * .42, h - .045}}, 14);
  Tube(m, k.b.At(0, h, 0), k.b.At(0, h + .006, 0), .05, .05, 10);
  Disc(m, k.b.At(0, h + .006, 0), {0, 1, 0}, .05, 10);
  for (int i = 0; i < 6; ++i) { const double a = i * kPi / 3; Tube(m, k.b.At(r * .55 * std::cos(a), h - .002, r * .55 * std::sin(a)), k.b.At(r * .55 * std::cos(a), h + .010, r * .55 * std::sin(a)), .014, .010, 6); }
}
void StepsPiece(Stock& k) {
  Writer t = k.Of(Surface::Timber, {.90f, .80f, .64f});
  const double h = k.o.h, u = k.u, v = k.v;
  const auto Rail = [&](double x, double z0, double z1) { // a leaning side
    const double l = std::hypot(h - .04, z1 - z0), a = std::atan2(z1 - z0, h - .04);
    Bar(t, k.b.On(x, 0, z0).Tip(a), -.014, 0, -.035, .014, l, .035, true, 4);
  };
  for (double e : {-1.0, 1.0}) { Rail(e * (u - .03), -v + .05, .05); Rail(e * (u - .07), v - .05, .12); }
  for (int i = 1; i <= 5; ++i) { const double y = h * i / 6, z = -v + .05 + (v) * (y / h); Bar(t, k.b, -u + .04, y - .012, z - .06, u - .04, y + .012, z + .07, false, 0); }
  Bar(t, k.b, -u + .01, h - .03, -.05, u - .01, h, .17, false, 0);
  for (double y : {h * .3, h * .7}) { const double z = v - .05 + (.12 - v + .05) * (y / h); Bar(t, k.b, -u + .07, y - .02, z - .008, u - .07, y + .02, z + .008, false, 0); }
}
void SeatPiece(Stock& k) {
  Writer m = k.Of(Surface::Metal, {.20f, .20f, .19f}), t = k.Of(Surface::Timber, {.72f, .56f, .40f});
  const double h = k.o.h, r = k.u - .01;
  Lathe(t, k.b.On(0, h - .03, 0), {{r - .02, 0}, {r, .008}, {r, .022}, {r - .015, .03}, {0, .027}}, 16);
  Disc(t, k.b.At(0, h - .03, 0), {0, -1, 0}, r - .02, 16);
  for (int i = 0; i < 4; ++i) { const double a = kPi / 4 + i * kPi / 2; Tube(m, k.b.At(r * std::cos(a), 0, r * std::sin(a)), k.b.At(r * .55 * std::cos(a), h - .03, r * .55 * std::sin(a)), .010, .010, 6); }
  for (int i = 0; i < 4; ++i) { const double a = kPi / 4 + i * kPi / 2, b = a + kPi / 2, q = r * .84; Tube(m, k.b.At(q * std::cos(a), .16, q * std::sin(a)), k.b.At(q * std::cos(b), .16, q * std::sin(b)), .006, .006, 5); }
}
void DeskPiece(Stock& k) {
  static const Tint paints[] = {{.32f, .38f, .34f}, {.42f, .40f, .34f}, {.30f, .33f, .36f}};
  const Tint t = paints[k.r.Int(3)];
  const double h = k.o.h, u = k.u, v = k.v;
  Writer m = k.Of(Surface::Metal, t), l = k.Of(Surface::Gloss, {.16f, .20f, .16f}), e = k.Of(Surface::Metal, {.55f, .54f, .50f});
  Bar(m, k.b, -u, h - .035, -v, u, h - .003, v, false, 0);
  Bar(l, k.b, -u + .015, h - .003, -v + .015, u - .015, h, v - .015, false, 63 & ~8);
  Bar(m, k.b, u - .40, .06, -v + .02, u - .02, h - .035, v - .02, true, 0);
  for (int i = 0; i < 3; ++i) { const double y = .09 + i * .205; Bar(m, k.b, u - .385, y, -v + .008, u - .035, y + .19, -v + .02, false, 32); Bar(e, k.b, u - .26, y + .10, -v - .010, u - .16, y + .115, -v + .008, false, 0); }
  for (double z : {-v + .04, v - .04}) Bar(m, k.b, -u + .02, 0, z - .015, -u + .05, h - .035, z + .015, true, 4 | 8);
  Bar(m, k.b, -u + .05, .30, v - .05, u - .40, h - .06, v - .035, false, 0);
  // a lamp that is out, and what was being written
  const double x = -u + .16;
  Writer g = k.Of(Surface::Metal, {.12f, .17f, .14f});
  Lathe(g, k.b.On(x, h, v - .14), {{.08, 0}, {.08, .012}, {.02, .024}, {0, .026}}, 14);
  Tube(g, k.b.At(x, h + .02, v - .14), k.b.At(x + .02, h + .34, v - .10), .007, .007, 6);
  Tube(g, k.b.At(x + .02, h + .34, v - .10), k.b.At(x + .10, h + .40, v - .26), .007, .007, 6);
  Lathe(g, k.b.On(x + .11, h + .30, v - .28), {{.095, 0}, {.09, .02}, {.045, .09}, {.02, .10}, {0, .10}}, 14);
  Clutter(k.p, k.Fore(-.1, h, v - .13), -u + .30, u - .16, .18, .45, k.r);
  const int n = 1 + k.r.Int(4);
  for (int i = 0; i < n; ++i) {
    static const int cells[] = {kSheetNote, kSheetReceipt, kSheetLetter, kSheetPlan, kSheetNews, kSheetCalendar};
    const double px = k.r.Range(-.30, .25), pz = k.r.Range(-v + .16, .05), a = k.r.Range(-.5, .5);
    Leaflet(k.p, k.b.On(px, h + .003 + .002 * i, pz).Tip(-kPi / 2).Roll(a), cells[k.r.Int(6)], .27);
  }
}
void SacksPiece(Stock& k) {
  static const Tint cloth[] = {{.42f, .35f, .24f}, {.36f, .31f, .23f}, {.46f, .41f, .31f}};
  const int n = 3 + k.r.Int(3);
  for (int i = 0; i < n; ++i) {
    const Tint dye = cloth[k.r.Int(3)];
    Writer c = k.Of(Surface::Cloth, dye, k.r.Range(.75, 1));
    const bool up = i >= 3;
    const double x = up ? -.22 + .42 * (i - 3) + k.r.Range(-.04, .04) : -k.u + .19 + i * .335, z = k.r.Range(-.03, .03), a = k.r.Range(-.12, .12), lean = up ? 0 : k.r.Range(-.06, .06), high = k.r.Range(.18, .23), y = up ? .215 : 0;
    const Base q = k.b.On(x, y, z).Turned(a).Roll(lean);
    Sack(c, q, high, k.r);
    Paint(c, {.62f, .56f, .44f});
    Band(c, q.At(0, std::max(high * .31, .078), -.263), q.Dir(0, 0, 1), .008, .029, .0355, 10, 0); // its string
  }
}
void CartPiece(Stock& k) {
  Writer m = k.Of(Surface::Metal, {.38f, .12f, .07f}), g = k.Of(Surface::CarTrim, {.05f, .05f, .05f}), t = k.Of(Surface::Timber, {.70f, .62f, .50f});
  const double u = k.u, v = k.v, h = k.o.h;
  Bar(t, k.b, -u, .17, -v, u, .20, v - .04, false, 0);
  for (double x : {-u + .02, u - .02}) Bar(m, k.b, x - .02, .14, -v, x + .02, .17, v - .04, false, 0);
  for (double x : {-u + .06, u - .06}) for (double z : {-v + .10, v - .16}) { const Base q = k.b.On(x, .07, z).Roll(kPi / 2); Lathe(g, q.On(0, -.02, 0), {{.055, 0}, {.068, .008}, {.068, .032}, {.055, .04}, {0, .04}}, 14); Disc(g, q.At(0, -.02, 0), q.Dir(0, -1, 0), .055, 14); }
  for (double x : {-u + .03, u - .03}) Tube(m, k.b.At(x, .16, v - .06), k.b.At(x, h, v - .015), .014, .014, 7);
  Tube(m, k.b.At(-u + .03, h, v - .015), k.b.At(u - .03, h, v - .015), .014, .014, 7);
  Tube(m, k.b.At(-u + .03, h * .6, v - .035), k.b.At(u - .03, h * .6, v - .035), .010, .010, 6);
  double y = .20;
  for (int i = k.r.Int(3); i >= 0; --i) { const double w = k.r.Range(.36, .5), d = k.r.Range(.4, .6), c = k.r.Range(.2, .3), a = k.r.Range(-.12, .12); Carton(k.p, k.b.On(0, y, -.10 - d / 2 + .04).Turned(a), w, d, c, k.r); y += c + .002; if (y > .62) break; }
}

// ------------------------------------------------------------------ what is fixed to the walls
/** A box where wires meet, on a tube down from the slab. */
void JunctionBox(Piece& p, const Base& b, double w, double h, double up, Rng& r) {
  static const Tint paints[] = {{.40f, .42f, .40f}, {.30f, .34f, .33f}, {.44f, .42f, .35f}};
  const Tint t = paints[r.Int(3)];
  Writer m = W(p, Surface::Metal);
  Mark(p, kStainShade, b.At(0, -.02, .001), b.Dir(w * .72, 0, 0), b.Dir(0, -h * .72, 0), b.z, .5);
  Paint(m, t);
  Bar(m, b, -w / 2, -h / 2, 0, w / 2, h / 2, .10, true, 16);
  Paint(m, t, .86);
  Bar(m, b, -w / 2 + .012, -h / 2 + .012, .10, w / 2 - .012, h / 2 - .012, .108, true, 16);
  Paint(m, {.10f, .10f, .10f});
  for (double x : {-1.0, 1.0}) for (double y : {-1.0, 1.0}) Disc(m, b.At(x * (w / 2 - .028), y * (h / 2 - .028), .109), b.z, .007, 6);
  if (w > .2) { Paint(m, {.60f, .46f, .05f}); Bar(m, b, -.045, h / 2 - .13, .108, .045, h / 2 - .05, .110, true, 63 & ~32); }
  Paint(m, {.50f, .51f, .49f});
  const int n = w > .2 ? 2 : 1;
  for (int k = 0; k < n; ++k) {
    const double x = n > 1 ? (k - .5) * w * .5 : 0;
    Tube(m, b.At(x, h / 2, .045), b.At(x, up, .045), .013, .013, 7);
    Tube(m, b.At(x, h / 2, .045), b.At(x, h / 2 + .03, .045), .020, .018, 7);
    for (double y = h / 2 + .30; y < up - .1; y += .62) Bar(m, b, x - .030, y - .010, 0, x + .030, y + .010, .060, false, 16);
  }
}
/** Tools on hooks. */
void ToolBoard(Piece& p, const Base& b, double w, double h, Rng& r) {
  Writer t = W(p, Surface::Timber), m = W(p, Surface::Metal), g = W(p, Surface::Wood);
  Paint(t, {.72f, .60f, .46f});
  Mark(p, kStainShade, b.At(0, -.03, .001), b.Dir(w * .58, 0, 0), b.Dir(0, -h * .60, 0), b.z, .5);
  Bar(t, b, -w / 2, -h / 2, 0, w / 2, h / 2, .018, false, 16);
  for (double x = -w / 2 + .10; x < w / 2 - .08; x += r.Range(.11, .19)) {
    const double y = h / 2 - .08, l = r.Range(.16, h - .2);
    Paint(m, {.35f, .35f, .34f});
    Tube(m, b.At(x, y, .018), b.At(x, y, .05), .004, .004, 5);
    if (r.Chance(.28)) continue; // its hook is empty
    if (r.Chance(.45)) { // a spanner
      Paint(m, {.45f, .45f, .44f}, r.Range(.6, 1));
      Bar(m, b, x - .010, y - l, .024, x + .010, y, .032, true, 0);
      for (double e : {y - l, y - .01}) { Tube(m, b.At(x, e, .022), b.At(x, e, .036), .024, .024, 6); Disc(m, b.At(x, e, .036), b.z, .024, 6); }
    } else { // a hammer, a file
      Paint(g, {.50f, .36f, .20f}, r.Range(.7, 1));
      Tube(g, b.At(x, y - l, .032), b.At(x, y - .02, .032), .012, .010, 6);
      Paint(m, {.22f, .22f, .22f});
      if (r.Chance(.6)) Bar(m, b, x - .05, y - .035, .018, x + .05, y - .002, .046, false, 0);
      else Bar(m, b, x - .012, y - l - .12, .026, x + .012, y - l, .036, true, 0);
    }
  }
}
/** What hangs along the walls of a tunnel or a room. */
void OnTheWall(Piece& p, const Level& L, int side, const std::vector<int>& pipesHere, const std::vector<int>& props) {
  const plan::Side& s = L.map.sides[static_cast<size_t>(side)];
  const plan::Shape& o = L.map.shapes[static_cast<size_t>(s.shape)];
  if (s.y0 > 0 || o.kind == pipes::Folded || o.kind == pipes::Doorway || o.kind == pipes::WayOut) return;
  WallSpace w(L.map, side);
  if (w.l < .7) return;
  Rng r(Hash(L.seed, static_cast<uint32_t>(side), 214));
  const Finish f = FinishOf(L, o.zone, o.kind);
  const bool room = o.kind != pipes::Tunnel;
  for (int k : pipesHere) {
    const pipes::Pipe& i = L.pipes[static_cast<size_t>(k)];
    if (std::min(i.a.y, i.b.y) > 2.2 && !room) continue;
    const P2 a{i.a.x, i.a.z}, b{i.b.x, i.b.z}, m = (a + b) * .5;
    if (std::abs(m.x - s.a.x) > w.l + 9 || std::abs(m.z - s.a.z) > w.l + 9) continue;
    w.Take(m, std::abs(plan::Dot(b - a, w.e)) / 2 + i.r, std::min(i.a.y, i.b.y) - i.r, std::max(i.a.y, i.b.y) + i.r, .36);
  }
  w.TakeThings(props);
  Wear age;
  age.gaps = f.wall == Surface::PeelPaint ? .16 : 0;
  age.gap[0] = age.gap[1] = kSheetBricks;
  age.from = .5;
  age.to = 2.2;
  age.bare = f.wall == Surface::PeelPaint ? Tint{.80f, .74f, .70f} : kWhite;
  Gaps(p, w, r, age);
  double t = 0;
  for (int k = std::max(1, static_cast<int>(w.l / (room ? 1.6 : 3.4))); k > 0; --k) {
    if (r.Chance(room ? .15 : .30)) continue;
    const int what = r.Int(room ? 13 : 8);
    if (what <= 1) { const bool big = r.Chance(.4); const double bw = big ? .30 : .16, bh = big ? .40 : .20, y = 1.35; if (w.Find(r, bw + .04, y - bh / 2, w.high - .03, &t)) JunctionBox(p, w.At(t, y), bw, bh, w.high - y, r); }
    else if (what == 2) { if (r.Chance(.5) && w.Find(r, .32, .85, 1.55, &t)) Extinguisher(p, w.At(t, 1.15)); }
    else if (what == 3) { if (r.Chance(.45) && w.Find(r, .74, .80, 1.56, &t)) HoseReel(p, w.At(t, 1.18), {.46f, .08f, .06f}); }
    else if (what == 4) { const double vw = r.Range(.3, .6), y = room ? w.high - .5 : 2.12; if (w.Find(r, vw + .06, y - .17, y + .17, &t)) Vent(p, w.At(t, y), vw, .26, {.34f, .35f, .33f}); }
    else if (what == 5) { if (w.Find(r, .36, 1.25, 1.75, &t)) { const double roll = r.Range(-.05, .05); Leaflet(p, w.At(t, 1.5, .004).Roll(roll), r.Chance(.5) ? kSheetNotice : r.Chance(.5) ? kSheetRules : kSheetMind, 0, {.86f, .84f, .76f}); } }
    else if (what == 6) { if (w.Find(r, .32, 0, .34, &t)) Bucket(p, w.Foot(t, .02), {.34f, .36f, .36f}); }
    else if (what == 7) { if (w.Find(r, .12, 0, w.high - .02, &t)) { const double rad = r.Range(.022, .045); Riser(p, w.Foot(t, 0), w.high, rad, {.40f, .42f, .40f}); } }
    else if (what == 8) { const double bw = r.Range(.8, 1.3); if (w.Find(r, bw, 1.15, 1.85, &t)) ToolBoard(p, w.At(t, 1.5), bw, .64, r); }
    else if (what == 9) { const double bw = r.Range(.7, 1.2); if (w.Find(r, bw + .1, 1.35, 1.95, &t)) WallShelf(p, w.At(t, 1.52), bw, .22, kDeal, .7, r); }
    else if (what == 10) { const double bw = r.Range(.6, 1.0); if (w.Find(r, bw + .1, .72, 1.72, &t)) Hooks(p, w.At(t, 1.64), bw, kDeal, .55, r); }
    else if (what == 11) { if (w.Find(r, .80, 1.12, 1.84, &t)) NoticeBoard(p, w.At(t, 1.48), .72, .56, kDeal, {.46f, .33f, .19f}, r, {kSheetNotice, kSheetNote, kSheetPlan, kSheetHours, kSheetCalendar, kSheetRules, kSheetPostcard}); }
    else { if (r.Chance(.3) && w.high > 2.7 && w.Find(r, .42, 2.05, 2.5, &t)) WallClock(p, w.At(t, 2.28), .17, {.24f, .22f, .20f}, r); else if (w.Find(r, .5, 0, .5, &t)) { const double a = r.Range(.22, .3), c = r.Range(.2, .26), h = r.Range(.18, .3); Carton(p, w.Foot(t, .02), a, c, h, r); } }
  }
}
/** A grating in the floor of a tunnel. */
void Drain(Piece& p, P2 q, double turn, double w, double d) {
  Mark(p, kStainPatch, {q.x, .001, q.z}, {std::cos(turn) * w * 1.3, 0, std::sin(turn) * w * 1.3}, {-std::sin(turn) * d * 2.4, 0, std::cos(turn) * d * 2.4}, {0, 1, 0}, .8);
  Writer m = W(p, Surface::RustMetal), k = W(p, Surface::Metal);
  const Base b = Standing(q.x, q.z, turn);
  Paint(k, {.012f, .012f, .012f});
  Bar(k, b, -w / 2, 0, -d / 2, w / 2, .003, d / 2, false, 63 & ~8);
  Paint(m, {.55f, .52f, .50f});
  for (double z : {-d / 2, d / 2 - .02}) Bar(m, b, -w / 2, 0, z, w / 2, .011, z + .02, false, 4);
  for (double x : {-w / 2, w / 2 - .02}) Bar(m, b, x, 0, -d / 2 + .02, x + .02, .011, d / 2 - .02, true, 4);
  for (double x = -w / 2 + .05; x < w / 2 - .04; x += .036) Bar(m, b, x - .007, 0, -d / 2 + .02, x + .007, .009, d / 2 - .02, true, 4 | 16 | 32);
}

void Thing(ChunkBuild& out, const plan::Prop& o) {
  Rng r(o.look);
  double high = o.h;
  switch (static_cast<pipes::Thing>(o.kind)) {
    case pipes::Thing::Boiler: BoilerPiece(out.main, o, r); break;
    case pipes::Thing::Tank: TankPiece(out.main, o, r); break;
    case pipes::Thing::Pump: PumpPiece(out.main, o, r); high = .62; break;
    case pipes::Thing::Cabinet: CabinetPiece(out.main, o, r); break;
    case pipes::Thing::Shelf: ShelfPiece(out.main, o, r); break;
    case pipes::Thing::Barrel: BarrelPiece(out.main, o, r); break;
    case pipes::Thing::Crate: CratePiece(out.main, o, r); break;
    default: {
      Stock k(out.main, o, kDeal);
      switch (static_cast<pipes::Thing>(o.kind)) {
        case pipes::Thing::Workbench: BenchPiece(k); break;
        case pipes::Thing::Locker: LockerPiece(k); break;
        case pipes::Thing::Spool: SpoolPiece(k); break;
        case pipes::Thing::Steps: StepsPiece(k); break;
        case pipes::Thing::Desk: DeskPiece(k); break;
        case pipes::Thing::Stool: SeatPiece(k); break;
        case pipes::Thing::Sacks: SacksPiece(k); break;
        default: CartPiece(k); break;
      }
    }
  }
  const bool round = o.kind == static_cast<int>(pipes::Thing::Barrel) || o.kind == static_cast<int>(pipes::Thing::Tank) || o.kind == static_cast<int>(pipes::Thing::Spool);
  if (!round) { out.solid.push_back({o.x, o.z, o.turn, o.w / 2, o.d / 2, 0, high}); return; }
  // four boxes across each other make a figure of eight sides
  const int n = o.w > 1.2 ? 8 : 4; // half as many boxes as corners
  for (int k = 0; k < n; ++k) out.solid.push_back({o.x, o.z, o.turn + (k + .5) * kPi / n, o.w * .5 * std::cos(kPi / (2 * n)), o.w * .5 * std::sin(kPi / (2 * n)), 0, high});
  if (o.kind == static_cast<int>(pipes::Thing::Tank) || r.Chance(.5)) { const int mark = r.Chance(.5) ? kStainRing : kStainRust; Mark(out.main, mark, {o.x, 0, o.z}, {o.w * .75, 0, 0}, {0, 0, o.w * .75}, {0, 1, 0}, r.Range(.6, 1)); }
}

} // namespace

namespace parts {
void PlantThing(ChunkBuild& out, const plan::Prop& o) { Thing(out, o); }
void PlantPipe(Piece& p, V3 a, V3 b, double r, int look) {
  static const Level none;
  pipes::Pipe i;
  i.a = {a.x, a.y, a.z};
  i.b = {b.x, b.y, b.z};
  i.r = r;
  i.look = static_cast<Look>(look % 7);
  PipePiece(p, none, i);
}
void JunctionBoxOn(Piece& p, const Base& b, double w, double h, double up, Rng& r) { JunctionBox(p, b, w, h, up, r); }
void ToolBoardOn(Piece& p, const Base& b, double w, double h, Rng& r) { ToolBoard(p, b, w, h, r); }
void DrainAt(Piece& p, plan::P2 q, double turn, double w, double d) { Drain(p, q, turn, w, d); }
void PlantTube(Piece& p, const plan::Lamp& l, double top, bool burns) {
  Holder(p, l, top);
  const Frame f(l.x, l.z, l.turn);
  Writer g = W(p, !burns ? Surface::Gloss : l.warm ? Surface::WarmTube : Surface::TubeLens);
  if (!burns) Paint(g, {.42f, .43f, .41f});
  Tube(g, f.At(-.585, l.y, 0), f.At(.585, l.y, 0), .017, .017, 8);
}
} // namespace parts

ChunkBuild BuildPipeChunk(const Level& L, int chunk, const pipes::Fuses& fuses) {
  ChunkBuild out;
  out.chunk = chunk;
  const plan::Chunk& c = L.map.chunks[static_cast<size_t>(chunk)];
  const pipes::Dressing& d = L.dressing[static_cast<size_t>(chunk)];
  for (int k : c.shapes) Ground(out.main, L, k);
  for (int k : c.sides) Upright(out, L, k);
  for (int k : c.sides) OnTheWall(out.main, L, k, d.pipes, c.props);
  for (int k : c.props) Thing(out, L.map.props[static_cast<size_t>(k)]);
  for (int k : c.lamps) LampPiece(out, L, k, fuses.Has(k));
  for (int k : d.pipes) PipePiece(out.main, L, L.pipes[static_cast<size_t>(k)], k);
  for (int k : d.fittings) { const pipes::Fitting& f = L.fittings[static_cast<size_t>(k)]; FittingPiece(out.main, f, L.map.HeightAt({f.at.x, f.at.z})); }
  for (const auto& w : d.wires) WirePiece(out.main, L, L.wires[static_cast<size_t>(w.first)], w.second);
  // what has dripped on the floor
  Rng r(Hash(L.seed, static_cast<uint32_t>(chunk), 213));
  for (int k : c.shapes) {
    const plan::Shape& s = L.map.shapes[static_cast<size_t>(k)];
    if (s.solid || s.kind == pipes::Folded || s.kind == pipes::Doorway || s.kind == pipes::WayOut) continue;
    if (s.kind == pipes::Tunnel) {
      const P2 e = plan::Unit(s.p[1] - s.p[0]);
      if (r.Chance(.12)) { P2 q{}; for (P2 v : s.p) q = q + v * (1.0 / static_cast<double>(s.p.size())); if (L.map.TopAt(q) == k && L.map.Clear(q, 1) > .5) Drain(out.main, q, std::atan2(e.z, e.x), .5, .24); }
      Litter(out.main, L.map, k, 60, {kSheetNews, kSheetCrumpled, kSheetShreds, kSheetReceipt, kSheetNote}, 215);
    } else {
      AgeFloor(out.main, L.map, k, 14, .7);
      Litter(out.main, L.map, k, 11, {kSheetNews, kSheetCrumpled, kSheetShreds, kSheetNote, kSheetPlan, kSheetReceipt}, 216);
    }
    if (!r.Chance(s.kind == pipes::Tunnel ? .22 : .8)) continue;
    P2 q{};
    for (P2 v : s.p) q = q + v * (1.0 / static_cast<double>(s.p.size()));
    q = q + (s.p[0] - q) * r.Range(-.4, .4);
    const double size = r.Range(.3, .8);
    if (L.map.TopAt(q) != k || L.map.Clear(q, 1) < size) continue;
    static const int cells[] = {kStainOil, 1, 2, kStainPatch, kStainRing, kStainCrack, 5, kStainScuff};
    const double t = r.Range(0, 2 * kPi), a = std::cos(t) * size, b = std::sin(t) * size;
    const int mark = cells[r.Int(8)];
    Mark(out.main, mark, {q.x, 0, q.z}, {a, 0, b}, {-b, 0, a}, {0, 1, 0}, r.Range(.5, 1));
  }
  Settle(out.main);
  return out;
}

IronLeaf BuildIronLeaf(const Level& L) {
  const pipes::DoorOut& d = L.door;
  IronLeaf out;
  const Frame f(d.x, d.z, d.turn); // u: through it, v: across
  const V3 hinge = f.At(-.02, 0, -d.w / 2);
  out.x = hinge.x;
  out.z = hinge.z;
  out.swing = -1;
  out.shut = {f.At(-.02, 0, 0).x, f.At(-.02, 0, 0).z, d.turn, .05, d.w / 2, 0, d.h};
  const Frame at(0, 0, d.turn);
  Writer w = W(out.piece, Surface::RustMetal), m = W(out.piece, Surface::Metal);
  Paint(w, {.27f, .34f, .42f}); // dark iron first, its rust second
  Block(w, at, -.025, .01, .01, .025, d.h - .01, d.w - .01, true, true);
  Paint(w, {.21f, .27f, .34f});
  for (double y0 : {.01, d.h * .5 - .06, d.h - .13}) Block(w, at, -.036, y0, .01, .036, y0 + .12, d.w - .01, true, true);
  for (double v0 : {.01, d.w - .13}) Block(w, at, -.036, .01, v0, .036, d.h - .01, v0 + .12, true, true);
  Paint(m, {.20f, .19f, .18f});
  for (double y : {.07, d.h * .5, d.h - .07}) for (double v = .07; v < d.w; v += .172) { Tube(m, at.At(-.036, y, v), at.At(-.046, y, v), .012, .008, 6); Disc(m, at.At(-.046, y, v), at.Dir(-1, 0, 0), .008, 6); }
  for (double y : {.30, d.h - .36}) Tube(m, at.At(-.05, y - .07, .0), at.At(-.05, y + .07, .0), .02, .02, 8);
  // a bar to pull it by
  Paint(m, {.42f, .41f, .38f});
  Tube(m, at.At(-.09, .92, d.w - .2), at.At(-.09, 1.22, d.w - .2), .011, .011, 8);
  for (double y : {.94, 1.20}) Tube(m, at.At(-.036, y, d.w - .2), at.At(-.09, y, d.w - .2), .009, .009, 6);
  Settle(out.piece);
  return out;
}

Piece BuildIronLock(const Level& L, bool live) {
  Piece out;
  const pipes::DoorOut& d = L.door;
  const Frame f(d.x, d.z, d.turn);
  Writer m = W(out, Surface::Metal);
  // the frame it shuts against: the recess is 1.3 wide and 2.25 high
  Paint(m, {.16f, .155f, .15f});
  for (double s : {-1.0, 1.0}) Block(m, f, -.09, 0, std::min(s * d.w / 2, s * .652), .03, d.h, std::max(s * d.w / 2, s * .652), false);
  Block(m, f, -.09, d.h, -.652, .03, 2.252, .652, false, true);
  // the magnet over the door, and its lamp
  Paint(m, {.44f, .45f, .43f});
  Block(m, f, -.17, d.h - .035, .06, -.088, d.h + .045, .44, true, true);
  Block(m, f, -.15, d.h + .06, -.10, -.088, d.h + .17, .10, true, true);
  Writer g = W(out, Surface::KeyGlow);
  Paint(g, {1.0f, .05f, .03f}, live ? 1.0 : .015);
  const V3 c = f.At(-.1515, d.h + .115, 0);
  const V3 v = f.Dir(0, 0, 1), n = f.Dir(-1, 0, 0);
  constexpr double k = .013;
  g.Quad(Add(Add(c, v, -k), {0, 1, 0}, -k), Add(Add(c, v, k), {0, 1, 0}, -k), Add(Add(c, v, k), {0, 1, 0}, k), Add(Add(c, v, -k), {0, 1, 0}, k), n);
  float* uv = &g.b.uv0[(g.b.Verts() - 4) * 2];
  const double cu = kMarkSolid % kMarkCols, cv = kMarkSolid / kMarkCols, us[4] = {cu + .3, cu + .7, cu + .7, cu + .3}, vs[4] = {cv + .7, cv + .7, cv + .3, cv + .3};
  for (int i = 0; i < 4; ++i) { uv[i * 2] = static_cast<float>(us[i] / kMarkCols); uv[i * 2 + 1] = static_cast<float>(vs[i] / kMarkRows); }
  Settle(out);
  return out;
}

} // namespace mesh
} // namespace yr
