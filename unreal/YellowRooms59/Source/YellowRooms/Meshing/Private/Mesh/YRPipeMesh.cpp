#include "Mesh/YRPipeMesh.h"

#include "Core/YRRng.h"
#include "YRMeshParts.h"

namespace yr {
namespace mesh {

using namespace parts;
using pipes::Level;
using pipes::Look;
using plan::P2;
using plan::Poly;

namespace {

constexpr double kPi = 3.14159265358979323846;

struct Tint { float r, g, b; };
void Paint(Writer& w, Tint t, double k = 1) {
  const auto c = [&](float v) { return static_cast<float>(std::min(1.0, v * k)); }; // colours travel as 8 bits
  w.r = c(t.r);
  w.g = c(t.g);
  w.bl = c(t.b);
}
V3 Of(pipes::V3 q) { return {q.x, q.y, q.z}; }
V3 Add(V3 a, V3 b, double k = 1) { return {a.x + b.x * k, a.y + b.y * k, a.z + b.z * k}; }

/** The upright frame of something turned about the vertical: u along it, v across, y up. */
struct Frame {
  double x, z, c, s;
  Frame(double px, double pz, double turn) : x(px), z(pz), c(std::cos(turn)), s(std::sin(turn)) {}
  V3 At(double u, double y, double v) const { return {x + c * u - s * v, y, z + s * u + c * v}; }
  V3 Dir(double u, double y, double v) const { return {c * u - s * v, y, s * u + c * v}; }
};

/** Four corners with texture coordinates of their own (m). */
void Face(Writer& w, const V3 (&p)[4], V3 n, const double (&uv)[8], const float (&k)[4]) {
  for (int i = 0; i < 4; ++i) w.Push(p[i], n, uv[i * 2], uv[i * 2 + 1], k[i]);
  w.Close(p[0], p[1], p[2], n);
}
/** A box in a frame, its texture running with it. */
void Block(Writer& w, const Frame& f, double u0, double y0, double v0, double u1, double y1, double v1, bool top = true, bool bottom = false) {
  const float one[4] = {1, 1, 1, 1};
  const auto side = [&](double au, double av, double bu, double bv, V3 n) {
    const V3 p[4] = {f.At(au, y0, av), f.At(bu, y0, bv), f.At(bu, y1, bv), f.At(au, y1, av)};
    const double l0 = std::abs(n.x) + std::abs(n.z) > 0 ? au + av : 0, l1 = bu + bv;
    Face(w, p, n, {l0, -y0, l1, -y0, l1, -y1, l0, -y1}, one);
  };
  side(u0, v0, u1, v0, f.Dir(0, 0, -1));
  side(u0, v1, u1, v1, f.Dir(0, 0, 1));
  side(u0, v0, u0, v1, f.Dir(-1, 0, 0));
  side(u1, v0, u1, v1, f.Dir(1, 0, 0));
  for (int e = 0; e < 2; ++e) {
    if (!(e ? top : bottom)) continue;
    const double y = e ? y1 : y0;
    const V3 p[4] = {f.At(u0, y, v0), f.At(u1, y, v0), f.At(u1, y, v1), f.At(u0, y, v1)};
    Face(w, p, {0, e ? 1.0 : -1.0, 0}, {u0, v0, u1, v0, u1, v1, u0, v1}, one);
  }
}

/** Two directions square to a line and to each other; `spin` turns those of an upright one. */
void Across(V3 d, V3& a, V3& b, double spin = 0) {
  a = std::abs(d.y) > 0.9 ? V3{std::cos(spin), 0, std::sin(spin)} : Norm(Cross(d, V3{0, 1, 0}));
  b = Cross(a, d);
}
/** Round (or, with few sides, square) stock from a to b, `r0` thick there and `r1` here. */
void Tube(Writer& w, V3 a, V3 b, double r0, double r1, int sides, double along = 0, double spin = 0) {
  const V3 d = Norm(Sub(b, a));
  const double l = std::sqrt(Dot(Sub(b, a), Sub(b, a)));
  if (l < 1e-6) return;
  V3 p, q;
  Across(d, p, q, spin);
  const double lean = (r0 - r1) / l;
  for (int k = 0; k < sides; ++k) {
    V3 c[4], n[4];
    for (int i = 0; i < 4; ++i) {
      const double t = 2 * kPi * (k + (i == 1 || i == 2)) / sides + kPi / sides;
      const V3 o = Add({p.x * std::cos(t), p.y * std::cos(t), p.z * std::cos(t)}, q, std::sin(t));
      c[i] = i < 2 ? Add(a, o, r0) : Add(b, o, r1);
      n[i] = Norm(Add(o, d, lean));
      const double span = 2 * kPi * std::max(r0, r1) / sides;
      w.Push(c[i], n[i], (i < 2 ? 0 : l) + along, (k + (i == 1 || i == 2)) * span);
    }
    w.Close(c[0], c[1], c[2], Norm(Add(n[0], n[1])));
  }
}
/** A flat round end. */
void Disc(Writer& w, V3 m, V3 n, double r, int sides, double spin = 0) {
  V3 p, q;
  Across(n, p, q, spin);
  const auto At = [&](int k) { const double t = 2 * kPi * k / sides + kPi / sides; return Add(Add(m, p, r * std::cos(t)), q, r * std::sin(t)); };
  for (int k = 1; k + 1 < sides; k += 2) {
    const V3 c[4] = {At(0), At(k), At(k + 1), At(std::min(k + 2, sides - 1))};
    for (const V3& v : c) w.Push(v, n, Dot(Sub(v, m), p), Dot(Sub(v, m), q));
    w.Close(c[0], c[1], c[2], n);
  }
}
/** A round lump where two lengths of pipe meet. */
void Ball(Writer& w, V3 m, double r, int around, int up, double spin = 0) {
  const auto Dir = [&](int i, int j) { const double t = 2 * kPi * i / around + spin, e = kPi * j / up - kPi / 2; return V3{std::cos(e) * std::cos(t), std::sin(e), std::cos(e) * std::sin(t)}; };
  for (int j = 0; j < up; ++j)
    for (int i = 0; i < around; ++i) {
      const V3 n[4] = {Dir(i, j), Dir(i + 1, j), Dir(i + 1, j + 1), Dir(i, j + 1)};
      for (int k = 0; k < 4; ++k) w.Push(Add(m, n[k], r), n[k], (i + (k == 1 || k == 2)) * r, (j + (k > 1)) * r);
      const V3 mid = Norm(Add(Add(n[0], n[1]), Add(n[2], n[3])));
      const V3 p0 = Add(m, n[0], r), p1 = Add(m, n[1], r), p2 = Add(m, n[2], r), p3 = Add(m, n[3], r);
      if (j) w.Close(p0, p1, p2, mid); else w.Close(p0, p2, p3, mid);
    }
}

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

/** Darker towards whatever stands on the floor: there is no ambient occlusion in the game. */
float Contact(double gap) { const double t = std::max(0.0, 1 - gap / 0.55); return static_cast<float>(1 - 0.5 * t * t); }

/** Which folded passage a point lies in, or -1: inside one everything counts in its own frame. */
int FoldAt(const Level& L, P2 q) {
  for (size_t k = 0; k < L.map.folds.size(); ++k) { const plan::Fold& f = L.map.folds[k]; if (std::abs(f.x - q.x) < 5 && std::abs(f.z - q.z) < 5) return static_cast<int>(k); }
  return -1;
}

// ------------------------------------------------------------------ floor, slab and walls
void Ground(Piece& p, const Level& L, int shape) {
  const plan::Shape& s = L.map.shapes[static_cast<size_t>(shape)];
  const Finish f = FinishOf(L, s.zone, s.kind);
  const P2 u = plan::Unit(s.p[1] - s.p[0]), v = plan::Left(u);
  const int fold = s.kind == pipes::Folded ? FoldAt(L, s.p[0]) : -1;
  // sliced so that the shade along the walls has corners to hang on
  double lo[2] = {1e9, 1e9}, hi[2] = {-1e9, -1e9};
  for (P2 q : s.p) { const double c[2] = {plan::Dot(q, u), plan::Dot(q, v)}; for (int k = 0; k < 2; ++k) { lo[k] = std::min(lo[k], c[k]); hi[k] = std::max(hi[k], c[k]); } }
  std::vector<double> at[2];
  for (int k = 0; k < 2; ++k) {
    const double l = hi[k] - lo[k];
    if (l > 1.2) { at[k].push_back(lo[k] + .45); at[k].push_back(hi[k] - .45); }
    const int n = static_cast<int>(l / 2.2);
    for (int i = 1; i < n; ++i) at[k].push_back(lo[k] + .45 + (l - .9) * i / n);
    std::sort(at[k].begin(), at[k].end());
  }
  std::vector<Poly> parts = L.map.Showing(shape);
  for (int k = 0; k < 2; ++k)
    for (double c : at[k]) {
      std::vector<Poly> next;
      const P2 on = (k ? v : u) * c, dir = k ? u : v * -1;
      for (const Poly& q : parts) for (const Poly& h : {plan::LeftOf(q, on, dir), plan::LeftOf(q, on, dir * -1)}) if (h.size() > 2 && plan::Area(h) > 1e-5) next.push_back(h);
      parts = std::move(next);
    }
  Writer floor = W(p, Surface::ConcreteFloor), slab = W(p, Surface::ConcreteCeiling);
  Paint(floor, f.floor);
  floor.a = static_cast<float>(f.water);
  Paint(slab, {.44f, .42f, .38f});
  slab.a = static_cast<float>(f.water * .8);
  for (const Poly& q : parts) {
    for (int e = 0; e < 2; ++e) {
      Writer& w = e ? slab : floor;
      const V3 n{0, e ? -1.0 : 1.0, 0};
      const double y = e ? s.height : 0;
      const uint32_t base = static_cast<uint32_t>(w.b.Verts());
      for (P2 c : q) { const P2 t = fold < 0 ? c : plan::ToFold(L.map.folds[static_cast<size_t>(fold)], c); w.Push({c.x, y, c.z}, n, t.x, t.z, Contact(L.map.Clear(c, .55))); }
      for (uint32_t k = 1; k + 1 < q.size(); ++k) {
        // an outline keeps its inside on the left with z up the page: seen from above that is clockwise in (x, y, z)
        const uint32_t i1 = base + k + (e ? 0 : 1), i2 = base + k + (e ? 1 : 0);
        w.b.idx.insert(w.b.idx.end(), {base, i1, i2});
      }
    }
  }
}

/** A stain, its middle at `at`, `u` and `v` from there to its right edge and its foot; just off the surface. */
void Mark(Piece& p, int cell, V3 at, V3 u, V3 v, V3 n, double strength) {
  Writer m = W(p, Surface::Stain);
  const V3 o = Add(at, n, 0.004);
  m.r = static_cast<float>(strength);
  m.g = m.bl = 1;
  const V3 c[4] = {Add(Add(o, u, -1), v), Add(Add(o, u), v), Add(Add(o, u), v, -1), Add(Add(o, u, -1), v, -1)};
  m.Quad(c[0], c[1], c[2], c[3], n);
  float* uv = &m.b.uv0[(m.b.Verts() - 4) * 2];
  const double cu = cell % kStainCols, cv = cell / kStainCols, us[4] = {cu, cu + 1, cu + 1, cu}, vs[4] = {cv + 1, cv + 1, cv, cv};
  for (int i = 0; i < 4; ++i) { uv[i * 2] = static_cast<float>(us[i] / kStainCols); uv[i * 2 + 1] = static_cast<float>(vs[i] / kStainRows); }
}

void Upright(ChunkBuild& out, const Level& L, int side) {
  const plan::Side& s = L.map.sides[static_cast<size_t>(side)];
  const plan::Shape& open = L.map.shapes[static_cast<size_t>(s.shape)];
  const Finish f = FinishOf(L, open.zone, open.kind);
  const P2 e = plan::Unit(s.b - s.a);
  const double l = plan::Length(s.b - s.a);
  const int fold = open.kind == pipes::Folded ? FoldAt(L, s.a) : -1;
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
  // its collision reaches into the wall, but not out of the far side of a sharp corner
  constexpr double thick = .2, thin = .02;
  const auto Deep = [&](double t) { for (double d : {.05, .1, .15, .2}) if (L.map.HeightAt(s.a + e * t - s.n * d) > 0) return false; return true; };
  double t0 = 0, t1 = l;
  while (t0 < l && !Deep(std::min(l, t0 + .01))) t0 += .06;
  while (t1 > t0 && !Deep(std::max(0.0, t1 - .01))) t1 -= .06;
  const auto box = [&](double from_, double to, double deep) {
    if (to - from_ < 1e-4) return;
    const P2 m = s.a + e * ((from_ + to) / 2) - s.n * (deep / 2);
    out.solid.push_back({m.x, m.z, std::atan2(e.z, e.x), (to - from_) / 2, deep / 2, 0, s.y1});
  };
  t0 = std::min(t0, l);
  t1 = std::max(t1, t0);
  box(0, t0, thin);
  box(t0, t1, thick);
  box(t1, l, thin);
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

void PipePiece(Piece& p, const Level& L, const pipes::Pipe& i) {
  const Metals m = MetalOf(i.look);
  Writer w = W(p, m.s);
  const V3 a = Of(i.a), b = Of(i.b), d = Norm(Sub(b, a));
  const double l = std::sqrt(Dot(Sub(b, a), Sub(b, a)));
  // its paint and what it was wrapped in follow the folded passage it runs through, if any
  const int fold = FoldAt(L, {(i.a.x + i.b.x) / 2, (i.a.z + i.b.z) / 2});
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
  Paint(w, m.t, .86 + .28 * Hash01(o.x + o.y + 0.004, o.z + 0.004, 5u));
  const int sides = SidesOf(i.r);
  Tube(w, a, b, i.r, i.r, sides, along, spin);
  if (i.r >= .03) { if (i.bendB) Ball(w, b, i.r * 1.03, sides, 4, spin); if (i.bendA) Ball(w, a, i.r * 1.03, sides, 4, spin); }
  if (i.r >= .03) { if (!i.bendB) Disc(w, b, d, i.r, sides, spin); if (!i.bendA) Disc(w, a, {-d.x, -d.y, -d.z}, i.r, sides, spin); }
  if (i.r < .035 || l < .9) return;
  // where two lengths are joined: a flange, or a band round the wrapping
  const bool wrap = i.look == Look::Lagging || i.look == Look::Foil;
  const double every = wrap ? 1.8 : 2.7, at0 = std::floor(along / every + 1e-6) * every - along;
  if (wrap) Paint(w, {.30f, .29f, .26f});
  for (double t = at0 + every * .5; t < l - .1234; t += every) { // no round numbers: every folded passage has to decide alike
    if (t < .1234) continue;
    const V3 q = Add(a, d, t);
    if (wrap) { Tube(w, Add(q, d, -.012), Add(q, d, .012), i.r + .004, i.r + .004, sides, 0, spin); continue; }
    Tube(w, Add(q, d, -.016), Add(q, d, .016), i.r * 1.45, i.r * 1.45, sides, 0, spin);
    Disc(w, Add(q, d, -.016), {-d.x, -d.y, -d.z}, i.r * 1.45, sides, spin);
    Disc(w, Add(q, d, .016), d, i.r * 1.45, sides, spin);
  }
}

void FittingPiece(Piece& p, const pipes::Fitting& f, double ceiling) {
  const V3 n{f.n.x, 0, f.n.z}, at = Of(f.at), s{-f.n.z, 0, f.n.x};
  const double spin = std::atan2(n.z, n.x);
  if (f.kind == pipes::Fitting::Hanger) { // a strap round the pipe on a rod from the slab; n runs along the pipe
    Writer w = W(p, Surface::Metal);
    Paint(w, {.24f, .24f, .23f});
    Tube(w, Add(at, n, -.015), Add(at, n, .015), f.size + .006, f.size + .006, SidesOf(f.size));
    Tube(w, {at.x, at.y + f.size, at.z}, {at.x, ceiling, at.z}, .005, .005, 4, 0, spin);
    return;
  }
  Writer w = W(p, Surface::Metal);
  if (f.kind == pipes::Fitting::Wheel) {
    Paint(w, {.30f, .31f, .30f});
    Tube(w, at, Add(at, n, .10), .014, .014, 6);
    Tube(w, Add(at, n, -.02), Add(at, n, .035), .035, .028, 7);
    Paint(w, {.50f, .06f, .04f});
    const V3 m = Add(at, n, .095);
    constexpr int k = 10;
    for (int i = 0; i < k; ++i) {
      const auto On = [&](int j) { const double t = 2 * kPi * j / k; return Add(Add(m, s, f.size * std::cos(t)), {0, 1, 0}, f.size * std::sin(t)); };
      Tube(w, On(i), On(i + 1), .008, .008, 4, 0, spin);
      if (i % 5 < 1 || i % 5 == 3) Tube(w, m, On(i), .006, .006, 4, 0, spin);
    }
    return;
  }
  Paint(w, {.34f, .33f, .30f});
  Tube(w, at, Add(at, n, .05), .010, .010, 6);
  Tube(w, Add(at, n, .045), Add(at, n, .075), f.size * .55, f.size * .55, 12);
  Paint(w, {.80f, .78f, .70f});
  Disc(w, Add(at, n, .076), n, f.size * .5, 12);
  Paint(w, {.05f, .05f, .05f});
  const V3 m = Add(at, n, .078);
  Tube(w, m, Add(Add(m, s, f.size * .28), {0, 1, 0}, f.size * .22), .0022, .0022, 4);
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
void LampPiece(ChunkBuild& out, const Level& L, int index, bool taken) {
  const plan::Lamp& l = L.map.lamps[static_cast<size_t>(index)];
  const Frame f(l.x, l.z, l.turn);
  Writer m = W(out.main, Surface::Metal);
  Paint(m, {.30f, .31f, .29f});
  Block(m, f, -.64, l.y + .045, -.045, .64, l.y + .10, .045, true, true);
  for (double s : {-1.0, 1.0}) Block(m, f, std::min(s * .61, s * .585), l.y - .03, -.02, std::max(s * .61, s * .585), l.y + .045, .02, false, true);
  const double top = L.map.HeightAt({l.x, l.z});
  for (double s : {-.42, .42}) Tube(m, f.At(s, l.y + .10, 0), f.At(s, top, 0), .006, .006, 4, 0, l.turn);
  // a guard of wire
  Paint(m, {.20f, .20f, .19f});
  for (double u = -.5; u <= .51; u += .25) { // hoops
    const double q[5][2] = {{-.06, .045}, {-.055, -.02}, {0, -.052}, {.055, -.02}, {.06, .045}};
    for (int k = 0; k < 4; ++k) Tube(m, f.At(u, l.y + q[k][1], q[k][0]), f.At(u, l.y + q[k + 1][1], q[k + 1][0]), .0025, .0025, 3, 0, l.turn);
  }
  for (double v : {-.056, .056}) Tube(m, f.At(-.55, l.y - .022, v), f.At(.55, l.y - .022, v), .0025, .0025, 3);
  Tube(m, f.At(-.55, l.y - .053, 0), f.At(.55, l.y - .053, 0), .0025, .0025, 3);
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
void Lying(Writer& w, const Frame& f, double u0, double u1, double y, double v, double r, int sides) { // a drum on its side
  Tube(w, f.At(u0, y, v), f.At(u1, y, v), r, r, sides);
  Disc(w, f.At(u0, y, v), f.Dir(-1, 0, 0), r, sides);
  Disc(w, f.At(u1, y, v), f.Dir(1, 0, 0), r, sides);
}

void BoilerPiece(Piece& p, const plan::Prop& o, Rng& r) {
  const bool lie = o.w >= o.d;
  const Frame f(o.x, o.z, o.turn + (lie ? 0 : kPi / 2) + (r.Chance(.5) ? kPi : 0));
  const double l = std::max(o.w, o.d) / 2, wide = std::min(o.w, o.d) / 2, rad = std::min(wide - .06, (o.h - .22) / 2), y = .2 + rad;
  Writer shell = W(p, r.Chance(.55) ? Surface::PipeWrap : Surface::RustMetal), steel = W(p, Surface::Metal);
  Paint(shell, shell.repeat == RepeatMetres(Surface::PipeWrap) ? Tint{.60f, .58f, .50f} : Tint{.8f, .76f, .74f});
  Tube(shell, f.At(-l + .22, y, 0), f.At(l - .1, y, 0), rad, rad, 20);
  Disc(shell, f.At(l - .1, y, 0), f.Dir(1, 0, 0), rad, 20);
  Paint(steel, {.17f, .17f, .165f});
  for (double u = -l + .5; u < l - .2; u += .85) Tube(steel, f.At(u - .02, y, 0), f.At(u + .02, y, 0), rad + .012, rad + .012, 20);
  for (double u : {-l * .55, l * .55}) Block(steel, f, u - .12, 0, -rad * .8, u + .12, y - rad * .55, rad * .8);
  // its front: a plate, two fire doors, gauges
  Tube(steel, f.At(-l + .1, y, 0), f.At(-l + .24, y, 0), rad + .05, rad + .05, 20);
  Disc(steel, f.At(-l + .1, y, 0), f.Dir(-1, 0, 0), rad + .05, 20);
  Paint(steel, {.25f, .24f, .22f});
  for (double v : {-rad * .42, rad * .42}) {
    Tube(steel, f.At(-l + .03, y - rad * .22, v), f.At(-l + .1, y - rad * .22, v), rad * .33, rad * .33, 14);
    Disc(steel, f.At(-l + .03, y - rad * .22, v), f.Dir(-1, 0, 0), rad * .33, 14);
    Block(steel, f, -l + .005, y - rad * .22 - .02, v - rad * .25, -l + .03, y - rad * .22 + .02, v + rad * .25);
  }
  Writer red = W(p, Surface::Metal);
  Paint(red, {.40f, .07f, .05f});
  Block(red, f, -l + .02, y + rad * .38, -.16, -l + .1, y + rad * .38 + .24, .16);
  Paint(steel, {.80f, .78f, .70f});
  for (double v : {-.30, .30}) { Tube(steel, f.At(-l + .04, y + rad * .52, v), f.At(-l + .1, y + rad * .52, v), .075, .075, 12); Disc(steel, f.At(-l + .04, y + rad * .52, v), f.Dir(-1, 0, 0), .07, 12); }
}

void TankPiece(Piece& p, const plan::Prop& o, Rng& r) {
  const Frame f(o.x, o.z, o.turn);
  const double rad = o.w / 2 - .04, high = o.h, dome = std::min(.4, rad * .35), foot = .24;
  const int look = r.Int(3);
  Writer w = W(p, look == 0 ? Surface::RustMetal : look == 1 ? Surface::PipeWrap : Surface::Metal), steel = W(p, Surface::Metal);
  Paint(w, look == 0 ? Tint{.85f, .8f, .78f} : look == 1 ? Tint{.70f, .68f, .60f} : Tint{.26f, .36f, .30f});
  const int n = rad > 1.2 ? 26 : 20;
  Tube(w, f.At(0, foot, 0), f.At(0, high - dome, 0), rad, rad, n);
  Tube(w, f.At(0, high - dome, 0), f.At(0, high - dome * .35, 0), rad, rad * .72, n);
  Tube(w, f.At(0, high - dome * .35, 0), f.At(0, high, 0), rad * .72, rad * .2, n);
  Disc(w, f.At(0, high, 0), {0, 1, 0}, rad * .2, n);
  Disc(w, f.At(0, foot, 0), {0, -1, 0}, rad, n);
  Paint(steel, {.15f, .15f, .145f});
  for (double y = foot + .3; y < high - dome; y += .75) Tube(steel, f.At(0, y - .025, 0), f.At(0, y + .025, 0), rad + .012, rad + .012, n);
  for (int k = 0; k < 6; ++k) { const double t = kPi * k / 3; Block(steel, f, rad * .8 * std::cos(t) - .06, 0, rad * .8 * std::sin(t) - .06, rad * .8 * std::cos(t) + .06, foot + .02, rad * .8 * std::sin(t) + .06); }
  // a manhole and a level glass on the side one is likely to see
  const double t = r.Int(4) * kPi / 2;
  const V3 out = f.Dir(std::cos(t), 0, std::sin(t)), m{o.x + out.x * (rad - .03), 1.0, o.z + out.z * (rad - .03)};
  Paint(steel, {.30f, .30f, .28f});
  if (rad > .7) { Tube(steel, m, Add(m, out, .07), .26, .26, 14); Disc(steel, Add(m, out, .07), out, .26, 14); }
}

void PumpPiece(Piece& p, const plan::Prop& o, Rng& r) {
  const Frame f(o.x, o.z, o.turn);
  Writer m = W(p, Surface::Metal);
  Paint(m, {.19f, .19f, .18f});
  Block(m, f, -o.w / 2, 0, -o.d / 2, o.w / 2, .12, o.d / 2);
  const Tint paint = r.Chance(.5) ? Tint{.14f, .27f, .33f} : Tint{.19f, .30f, .21f};
  Paint(m, paint);
  Lying(m, f, -.04, o.w / 2 - .06, .38, 0, .17, 12);
  Paint(m, {.12f, .12f, .12f});
  for (double u = .06; u < o.w / 2 - .12; u += .07) Tube(m, f.At(u, .38, 0), f.At(u + .012, .38, 0), .185, .185, 12);
  Block(m, f, 0, .12, -.12, o.w / 2 - .12, .24, .12, false);
  Tube(m, f.At(-.18, .38, 0), f.At(0, .38, 0), .03, .03, 8);
  Paint(m, paint, .8);
  Tube(m, f.At(-.34, .36, 0), f.At(-.18, .36, 0), .21, .21, 14);
  Disc(m, f.At(-.34, .36, 0), f.Dir(-1, 0, 0), .21, 14);
  Disc(m, f.At(-.18, .36, 0), f.Dir(1, 0, 0), .21, 14);
  Block(m, f, -.36, .12, -.14, -.16, .22, .14, false);
  Tube(m, f.At(-o.w * .3, .5, 0), f.At(-o.w * .3, .56, 0), .085, .085, 10);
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
  for (double y : {.02, o.h * .34, o.h * .66, o.h - .02}) Tube(w, f.At(0, y - .014, 0), f.At(0, y + .014, 0), rad + .012, rad + .012, 16);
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
  }
  const bool round = o.kind == static_cast<int>(pipes::Thing::Barrel) || o.kind == static_cast<int>(pipes::Thing::Tank);
  if (!round) { out.solid.push_back({o.x, o.z, o.turn, o.w / 2, o.d / 2, 0, high}); return; }
  // four boxes across each other make a figure of eight sides
  for (int k = 0; k < 4; ++k) out.solid.push_back({o.x, o.z, o.turn + (k + .5) * kPi / 4, o.w * .5 * std::cos(kPi / 8), o.w * .5 * std::sin(kPi / 8), 0, high});
  if (o.kind == static_cast<int>(pipes::Thing::Tank) || r.Chance(.5)) Mark(out.main, r.Chance(.5) ? kStainRing : kStainRust, {o.x, 0, o.z}, {o.w * .75, 0, 0}, {0, 0, o.w * .75}, {0, 1, 0}, r.Range(.6, 1));
}

} // namespace

ChunkBuild BuildPipeChunk(const Level& L, int chunk, const pipes::Fuses& fuses) {
  ChunkBuild out;
  out.chunk = chunk;
  const plan::Chunk& c = L.map.chunks[static_cast<size_t>(chunk)];
  const pipes::Dressing& d = L.dressing[static_cast<size_t>(chunk)];
  for (int k : c.shapes) Ground(out.main, L, k);
  for (int k : c.sides) Upright(out, L, k);
  for (int k : c.props) Thing(out, L.map.props[static_cast<size_t>(k)]);
  for (int k : c.lamps) LampPiece(out, L, k, fuses.Has(k));
  for (int k : d.pipes) PipePiece(out.main, L, L.pipes[static_cast<size_t>(k)]);
  for (int k : d.fittings) { const pipes::Fitting& f = L.fittings[static_cast<size_t>(k)]; FittingPiece(out.main, f, L.map.HeightAt({f.at.x, f.at.z})); }
  for (const auto& w : d.wires) WirePiece(out.main, L, L.wires[static_cast<size_t>(w.first)], w.second);
  // what has dripped on the floor
  Rng r(Hash(L.seed, static_cast<uint32_t>(chunk), 213));
  for (int k : c.shapes) {
    const plan::Shape& s = L.map.shapes[static_cast<size_t>(k)];
    if (s.kind == pipes::Folded || s.kind == pipes::Doorway || s.kind == pipes::WayOut || !r.Chance(s.kind == pipes::Tunnel ? .22 : .8)) continue;
    P2 q{};
    for (P2 v : s.p) q = q + v * (1.0 / s.p.size());
    q = q + (s.p[0] - q) * r.Range(-.4, .4);
    const double size = r.Range(.3, .8);
    if (L.map.TopAt(q) != k || L.map.Clear(q, 1) < size) continue;
    static const int cells[] = {kStainOil, 1, 2, kStainPatch, kStainRing, kStainCrack, 5, kStainScuff};
    const double t = r.Range(0, 2 * kPi), a = std::cos(t) * size, b = std::sin(t) * size;
    Mark(out.main, cells[r.Int(8)], {q.x, 0, q.z}, {a, 0, b}, {-b, 0, a}, {0, 1, 0}, r.Range(.5, 1));
  }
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
  return out;
}

} // namespace mesh
} // namespace yr
