#include "Mesh/YRPoolsMesh.h"

#include "Core/YRSchool.h"
#include "YRPlanMeshParts.h"

#include <map>

namespace yr {
namespace mesh {

using namespace parts;
using plan::P2;
using plan::Poly;
using pools::Level;
using pools::Thing;

namespace {

constexpr double kDip = .02; // m a wall goes on under the water
constexpr Tint kCream{1.f, .97f, .90f}, kSteel{.56f, .58f, .58f}, kIron{.13f, .15f, .15f}, kWhite{.93f, .92f, .88f};

struct Decor { Tint tile, line, deep, cloth; }; // of the walls, of bands and edges, of a hall that is all of that, of what lies about
const Decor& DecorOf(const Level& L, int zone) {
  static const Decor all[] = {
      {{1.f, .97f, .90f}, {.07f, .24f, .20f}, {.24f, .42f, .36f}, {.20f, .42f, .36f}},   // cream and bottle green
      {{.97f, .97f, .93f}, {.09f, .30f, .36f}, {.40f, .62f, .62f}, {.62f, .30f, .16f}},  // white and teal
      {{1.f, .94f, .83f}, {.44f, .22f, .10f}, {.66f, .48f, .32f}, {.70f, .56f, .30f}},   // ivory and brown
      {{.93f, .97f, .92f}, {.06f, .14f, .30f}, {.34f, .46f, .60f}, {.16f, .24f, .42f}},  // pale green and navy
      {{1.f, .95f, .88f}, {.46f, .13f, .09f}, {.74f, .50f, .42f}, {.55f, .18f, .13f}}};  // cream and oxide red
  return all[zone >= 0 ? L.zones[static_cast<size_t>(zone)].look % 5 : 0];
}
Tint Near(Tint t, double by) { const auto c = [&](float v) { return static_cast<float>(std::min(1.0, v * by)); }; return {c(t.r), c(t.g), c(t.b)}; }

const pools::Window* WindowOf(const Level& L, int shape) {
  const int k = shape >= 0 ? L.windowOf[static_cast<size_t>(shape)] : -1;
  return k >= 0 ? &L.windows[static_cast<size_t>(k)] : nullptr;
}
/** What lies in a room as part of it, basins and steps and islands, is lit and looks as the room does. */
int RoomOf(const Level& L, int shape) {
  const plan::Shape& s = L.map.shapes[static_cast<size_t>(shape)];
  if (s.kind != pools::Basin && s.kind != pools::Island && s.kind != pools::Step && s.kind != pools::WayOut) return shape;
  P2 m{};
  for (P2 q : s.p) m = m + q * (1.0 / static_cast<double>(s.p.size()));
  int best = -1; // the uppermost room under it
  std::vector<int> near;
  L.map.Near(m.x - .01, m.z - .01, m.x + .01, m.z + .01, near);
  for (int k : near) {
    const plan::Shape& o = L.map.shapes[static_cast<size_t>(k)];
    if (k < shape && k > best && !o.solid && o.kind != pools::Basin && o.kind != pools::Island && o.kind != pools::Step && plan::Inside(o.p, m)) best = k;
  }
  return best >= 0 ? best : shape;
}

/** How the walls of a room are tiled, and how bright it is there. */
struct Look {
  WallLook wall;
  Coat floor, ceiling;
  Tint line;
  double glow = .09, shimmer = 0; // how light the walls are; how much of the sun the water throws at them
  double hue = 0;                 // of the water
};
Look LookOf(const Level& L, int shape) {
  const plan::Shape& s = L.map.shapes[static_cast<size_t>(shape)];
  const Decor& d = DecorOf(L, s.kind == pools::Folded ? -1 : s.zone);
  const bool way = s.kind == pools::Folded || s.kind == pools::Walk || s.kind == pools::Ring;
  const auto H = [&](uint32_t salt) { return way ? .5 : Hash01(shape, s.zone, salt); };
  Look o;
  Tint tile = Near(d.tile, .94 + .06 * H(1));
  Surface wall = Surface::PoolTile, floor = Surface::PoolTile;
  Tint under = Near(tile, .92);
  const double high = s.height;
  o.line = d.line;
  const double a = H(2);
  double band = 0, wide = .10;
  if (!way && a < .10) { wall = Surface::Mosaic; tile = d.deep; }             // small tiles from floor to ceiling
  else if (!way && a < .40) { band = 1.10; wide = .10; }                       // one course all round
  else if (!way && a < .56) { band = 1.70; wide = .025 * 4; }
  if (H(3) < .34) { floor = Surface::Mosaic; under = Near(d.tile, .84); }
  if (s.kind == pools::Dark || s.kind == pools::Source) { wall = Surface::Mosaic; tile = Near(d.deep, .55); band = 0; under = tile; o.hue = .8; if (s.kind == pools::Dark) o.glow = .07; }
  if (s.kind == pools::Doorway) band = 0;
  std::vector<WallLook::Course>& c = o.wall.courses;
  const bool wet = L.floor[static_cast<size_t>(shape)] < pools::kWater;
  if (wet) c.push_back({s.kind == pools::Source ? .1 : -.16, Surface::Mosaic, d.line}); // where the water comes to
  else c.push_back({.10, wall == Surface::Mosaic ? Surface::Mosaic : Surface::PoolTile, d.line});
  if (band > 0) { c.push_back({band, wall, tile}); c.push_back({band + wide, Surface::Mosaic, d.line}); }
  c.push_back({high, wall, Near(tile, band > 0 ? 1.03 : 1)});
  o.wall.foot = wet ? pools::kWater - kDip : L.floor[static_cast<size_t>(shape)];
  o.wall.solid = L.floor[static_cast<size_t>(shape)] < 0 ? pools::kBed - .05 : 0;
  o.floor = {floor, under, 0};
  const bool dark = s.kind == pools::Dark || s.kind == pools::Source;
  o.ceiling = {Surface::PoolTile, dark ? Near(d.deep, .46) : Near(d.tile, .97), 0};
  if (!way && !dark && H(4) < .26) o.ceiling = {Surface::Plaster, {.90f, .88f, .82f}, 0};
  if (o.hue == 0) o.hue = .5 * H(5);
  if (const pools::Window* w = WindowOf(L, shape)) { o.glow = .42 + .05 * std::min(5, w->count); o.shimmer = w->sun && wet ? 1 : 0; }
  return o;
}

/** Writes how whatever was added since the last call lies to the windows of its room (as in Level 4). */
struct Tagger {
  Piece& p;
  const Level& L;
  std::array<size_t, kSurfaces> done{};
  void To(int room) {
    const pools::Window* w = WindowOf(L, room);
    if (w && !w->sun) w = nullptr;
    if (w) for (size_t s = 0; s < done.size() && w; ++s) for (size_t v = done[s]; v < p.surf[s].Verts() && w; ++v) if (plan::Dot(P2{p.surf[s].pos[v * 3], p.surf[s].pos[v * 3 + 2]} - w->at, w->n) < -.2) w = nullptr;
    const double code = w ? SunCode(w->count, w->head) : 0;
    const P2 side = w ? plan::Left(w->n) : P2{};
    for (size_t s = 0; s < done.size(); ++s) {
      Buffer& b = p.surf[s];
      for (size_t v = done[s]; v < b.Verts(); ++v) {
        if (b.sun.size() / 4 > v) continue; // it brought its own
        if (!w) { b.sun.insert(b.sun.end(), {0.f, 0.f, 0.f, 0.f}); continue; }
        const P2 q = P2{b.pos[v * 3], b.pos[v * 3 + 2]} - w->at;
        for (double x : {plan::Dot(q, side), plan::Dot(q, w->n), w->n.x * code, w->n.z * code}) b.sun.push_back(static_cast<float>(x));
      }
      done[s] = b.Verts();
    }
  }
};

// ------------------------------------------------------------------ water
/** How light it is round the water of a room, which it gives back: less with every metre from the windows, more round a lamp. */
struct Glow {
  const pools::Window* w;
  double base;
  std::vector<std::pair<P2, double>> bulbs;
  Glow(const Level& L, int room, const Look& look) : w(WindowOf(L, room)), base(look.glow) {
    const Poly& in = L.map.shapes[static_cast<size_t>(room)].p;
    for (int k : L.map.chunks[static_cast<size_t>(L.map.ChunkOf(room))].lamps) { const plan::Lamp& l = L.map.lamps[static_cast<size_t>(k)]; if (!l.side && plan::Inside(in, {l.x, l.z})) bulbs.push_back({{l.x, l.z}, l.power}); }
  }
  double At(P2 q) const {
    double g = w ? .09 + (base - .09) * std::exp(-std::max(0.0, plan::Dot(q - w->at, w->n)) / 9) : base;
    for (const auto& b : bulbs) { const double d = plan::Length(q - b.first) / 4; g += .36 * b.second / (1 + d * d); }
    return std::min(1.0, g);
  }
};
void LayWater(Piece& p, const Level& L, int shape, int room, const Look& look) {
  const int water = L.waterOf[static_cast<size_t>(shape)];
  std::vector<Poly> parts = L.map.Showing(shape);
  Slice(parts, P2{1, 0}, kWaterGrid);
  const Glow glow(L, room, look);
  Buffer& b = p.surf[static_cast<size_t>(Surface::Ripple)];
  struct Known { uint32_t id; int from; };
  std::map<std::array<long, 3>, Known> had; // corners are shared: the ripples of each are worked out once
  // `within`: a point of the same piece, for on the very line of a wall nothing can be said of what is seen.
  // `from`: seen from that spring; -1: from the first that is seen
  const auto Corner = [&](P2 q, P2 within, int from) {
    const std::array<long, 3> key{std::lround(q.x * 2000), std::lround(q.z * 2000), from};
    const auto it = had.find(key);
    if (it != had.end()) return it->second;
    const double off = plan::Length(within - q);
    const pools::Ripples r = pools::At(L, water, off > .02 ? q + (within - q) * (.01 / off) : q, from);
    const uint32_t id = static_cast<uint32_t>(b.Verts());
    const auto f = [](double v) { return static_cast<float>(v); };
    b.pos.insert(b.pos.end(), {f(q.x), f(pools::kWater), f(q.z)});
    b.nrm.insert(b.nrm.end(), {0.f, 1.f, 0.f});
    b.uv0.insert(b.uv0.end(), {f(r.first.gone / kRippleRepeat), f(r.second.gone / kRippleRepeat)});
    b.uv1.insert(b.uv1.end(), {f(glow.At(q)), f(look.hue)});
    const auto c = [&](double v) { return f(std::min(1.0, std::max(0.0, .5 + .5 * v))); };
    b.col.insert(b.col.end(), {c(r.first.way.x * r.first.high), c(r.first.way.z * r.first.high), c(r.second.way.x * r.second.high), c(r.second.way.z * r.second.high)});
    const Known k{id, r.from};
    had.emplace(key, k);
    return k;
  };
  for (const Poly& q : parts) {
    P2 mid;
    for (P2 c : q) mid = mid + c * (1.0 / static_cast<double>(q.size()));
    // all of a piece belongs to one set of ripples: between two of them nothing runs anywhere
    int from = -1;
    bool mixed = false;
    for (P2 c : q) { const int k = Corner(c, mid, -1).from; mixed = mixed || (from >= 0 && k != from); from = from < 0 ? k : std::min(from, k); }
    std::vector<uint32_t> at;
    for (P2 c : q) { const uint32_t k = Corner(c, mid, mixed ? from : -1).id; if (at.empty() || (at.back() != k && at.front() != k)) at.push_back(k); }
    for (size_t k = 1; k + 1 < at.size(); ++k) {
      const auto On = [&](uint32_t v) { return P2{b.pos[v * 3], b.pos[v * 3 + 2]}; };
      if (std::abs(plan::Cross(On(at[k]) - On(at[0]), On(at[k + 1]) - On(at[0]))) > 2e-5) b.idx.insert(b.idx.end(), {at[0], at[k + 1], at[k]}); // thinner than a hair: left out
    }
  }
}

// ------------------------------------------------------------------ windows
std::vector<WallHole> HolesOf(const Level& L, const plan::Side& s) {
  std::vector<WallHole> out;
  const pools::Window* w = WindowOf(L, s.shape);
  if (s.y0 > 0 || !w || w->shape != s.shape || plan::Dot(w->n, s.n) < .9999 || std::abs(plan::Dot(w->at - s.a, s.n)) > 1e-4) return out;
  const P2 e = plan::Unit(s.b - s.a);
  const double l = plan::Length(s.b - s.a), t = plan::Dot(w->at - s.a, e);
  if (t < 0 || t > l) return out;
  for (int i = 0; i < w->count; ++i) { const double m = t + (i - (w->count - 1) / 2.0) * school::kPitch; out.push_back({m - school::kPane / 2, m + school::kPane / 2, school::kSill, w->head}); }
  std::sort(out.begin(), out.end(), [](const WallHole& a, const WallHole& b) { return a.t0 < b.t0; });
  return out;
}
void WindowPiece(Piece& p, const Level& L, int index) {
  constexpr double kDeepIn = .075;
  const pools::Window& w = L.windows[static_cast<size_t>(index)];
  const Look look = LookOf(L, w.shape);
  const Base row = Hanging(w.at, 0, w.n, Hash01(w.at.x, w.at.z, 51) * 3);
  const double code = SunCode(w.count, w.head), y0 = school::kSill, y1 = w.head, half = school::kPane / 2, high = y1 - y0, z = -kDeepIn;
  for (int i = 0; i < w.count; ++i) {
    const Base b = row.On((i - (w.count - 1) / 2.0) * school::kPitch, 0, 0);
    Writer g = W(p, Surface::WindowGlass);
    Face(g, {b.At(-half, y0, z), b.At(half, y0, z), b.At(half, y1, z), b.At(-half, y1, z)}, b.z, {0, 1, 1, 1, 1, 0, 0, 0}, {1, 1, 1, 1});
    for (int k = 0; k < 4; ++k) for (double x : {0.0, -1.0, w.n.x * code, w.n.z * code}) g.b.sun.push_back(static_cast<float>(x)); // a pane knows only which way it looks
    Writer r = W(p, Surface::Mosaic);
    Paint(r, look.line);
    r.a = 0;
    const float in[4] = {.72f, .72f, 1, 1};
    Face(r, {b.At(-half, y0, z), b.At(-half, y1, z), b.At(-half, y1, 0), b.At(-half, y0, 0)}, b.x, {0, -y0, 0, -y1, .1, -y1, .1, -y0}, in);
    Face(r, {b.At(half, y0, z), b.At(half, y1, z), b.At(half, y1, 0), b.At(half, y0, 0)}, b.Dir(-1, 0, 0), {0, -y0, 0, -y1, .1, -y1, .1, -y0}, in);
    Face(r, {b.At(-half, y1, z), b.At(half, y1, z), b.At(half, y1, 0), b.At(-half, y1, 0)}, {0, -1, 0}, {-half, 0, half, 0, half, .1, -half, .1}, in);
    Face(r, {b.At(-half, y0, z), b.At(half, y0, z), b.At(half, y0, 0), b.At(-half, y0, 0)}, {0, 1, 0}, {-half, 0, half, 0, half, .1, -half, .1}, in);
    // bars: where the sun finds them too (school::SunThrough)
    Writer f = W(p, Surface::Gloss);
    Paint(f, {.80f, .80f, .76f});
    Bar(f, b, -.03, y0, z, .03, y1, z + .034, true, 4 | 8 | 16);
    for (int k = 0; k < 2; ++k) { const double y = y0 + (k ? .70 : .36) * high, t = k ? .035 : .02; for (double s : {-1.0, 1.0}) Bar(f, b, std::min(s * .03, s * half), y - t, z, std::max(s * .03, s * half), y + t, z + .030, false, 1 | 2 | 16); }
    for (double s : {-1.0, 1.0}) Bar(f, b, std::min(s * half, s * (half - .045)), y0, z, std::max(s * half, s * (half - .045)), y1, z + .028, true, 4 | 8 | 16);
  }
}

// ------------------------------------------------------------------ doorways
/** The round head of a doorway: what fills the corners between it and the straight one the plan knows. */
void Arch(Piece& p, const Level& L, const pools::Opening& o) {
  if (o.rise <= 0) return;
  const double half = o.w / 2, foot = o.h - o.rise;
  const int n = o.w > 2 ? 14 : 10;
  const P2 e = plan::Left(o.n);
  const auto At = [&](int k) { const double t = kPi * k / n; return P2{-half * std::cos(t), foot + o.rise * std::sin(t)}; }; // across, up
  const auto P = [&](P2 at, double x, double y) { const P2 q = at + e * x; return V3{q.x, y, q.z}; };
  for (int side = 0; side < 2; ++side) {
    const P2 at = side ? o.b : o.a, out = side ? o.n : o.n * -1;
    const int room = L.map.FloorAt(at + out * .1);
    if (room < 0) continue;
    const Look look = LookOf(L, RoomOf(L, room));
    const WallLook::Course& c = look.wall.courses.back();
    Writer w = W(p, c.s);
    Paint(w, c.t);
    w.a = 0;
    const P2 m = at - out * .002; // just within the opening, so that nothing lies in one plane with the wall
    const V3 to{out.x, 0, out.z};
    for (int k = 0; k < n; ++k) {
      const P2 a = At(k), b = At(k + 1);
      const double from = plan::Dot(at, e);
      if (o.h - std::max(a.z, b.z) < 1e-4 && o.h - std::min(a.z, b.z) < 1e-4) continue;
      if (o.h - b.z > 1e-4) Face(w, {P(m, a.x, a.z), P(m, b.x, b.z), P(m, b.x, o.h), P(m, a.x, o.h)}, to, {from + a.x, -a.z, from + b.x, -b.z, from + b.x, -o.h, from + a.x, -o.h}, {1, 1, 1, 1});
      else Face(w, {P(m, a.x, o.h), P(m, a.x, a.z), P(m, b.x, b.z), P(m, b.x, o.h)}, to, {from + a.x, -o.h, from + a.x, -a.z, from + b.x, -b.z, from + b.x, -o.h}, {1, 1, 1, 1}); // it comes to a point there
    }
    // a course round it, a hand wide
    Writer r = W(p, Surface::Mosaic);
    Paint(r, look.line);
    r.a = 0;
    constexpr double ring = .10;
    for (int k = 0; k < n; ++k) {
      const auto Out = [&](P2 q) { const P2 d = plan::Unit(P2{q.x / (half * half), (q.z - foot) / (o.rise * o.rise)}); return q + d * ring; };
      const P2 a = At(k), b = At(k + 1), c0 = Out(a), c1 = Out(b), f = at + out * .004;
      const double l = plan::Length(b - a);
      Face(r, {P(f, a.x, a.z), P(f, b.x, b.z), P(f, c1.x, c1.z), P(f, c0.x, c0.z)}, to, {l * k, 0, l * (k + 1), 0, l * (k + 1), -ring, l * k, -ring}, {1, 1, 1, 1});
    }
  }
  // its underside
  Writer w = W(p, Surface::PoolTile);
  const Look mine = LookOf(L, L.map.FloorAt((o.a + o.b) * .5));
  Paint(w, mine.wall.courses.back().t, .94);
  w.a = 0;
  double l = 0;
  for (int k = 0; k < n; ++k) {
    const P2 a = At(k), b = At(k + 1), up = plan::Unit(P2{-(a.x + b.x) / 2 / (half * half), -((a.z + b.z) / 2 - foot) / (o.rise * o.rise)});
    const auto N = [&](P2 q) { const P2 d = q.z - foot < 1e-9 ? P2{q.x < 0 ? 1.0 : -1.0, 0} : plan::Unit(P2{-q.x / (half * half), -(q.z - foot) / (o.rise * o.rise)}); return V3{e.x * d.x, d.z, e.z * d.x}; };
    const V3 q[4] = {P(o.a, a.x, a.z), P(o.a, b.x, b.z), P(o.b, b.x, b.z), P(o.b, a.x, a.z)};
    const double deep = plan::Length(o.b - o.a), next = l + plan::Length(b - a);
    w.Push(q[0], N(a), l, 0);
    w.Push(q[1], N(b), next, 0);
    w.Push(q[2], N(b), next, deep);
    w.Push(q[3], N(a), l, deep);
    w.Close(q[0], q[1], q[2], V3{e.x * up.x, up.z, e.z * up.x});
    l = next;
  }
}

// ------------------------------------------------------------------ edges and steps
constexpr double kNosing = .20;
void EdgePiece(Piece& p, const Level& L, const pools::Edge& o, Tint line) {
  Writer w = W(p, Surface::Mosaic);
  Paint(w, line);
  w.a = 0;
  const P2 e = plan::Unit(o.b - o.a), back = o.n * -kNosing;
  const double l = plan::Length(o.b - o.a), m = o.mitre * kNosing, y = .005;
  const V3 a{o.a.x, y, o.a.z}, b{o.b.x, y, o.b.z};
  const P2 c = o.b + back + e * m, d = o.a + back - e * m;
  Face(w, {a, b, V3{c.x, y, c.z}, V3{d.x, y, d.z}}, {0, 1, 0}, {0, 0, l, 0, l + m, kNosing, -m, kNosing}, {1, 1, 1, 1});
  const double foot = pools::kWater - kDip;
  Face(w, {V3{o.a.x, foot, o.a.z}, V3{o.b.x, foot, o.b.z}, b, a}, {o.n.x, 0, o.n.z}, {0, -foot, l, -foot, l, -y, 0, -y}, {.7f, .7f, 1, 1});
  (void)L;
}
void FlightPiece(ChunkBuild& out, const Level& L, const pools::Flight& f, const Look& look) {
  Piece& p = out.main;
  Writer w = W(p, look.floor.s), n = W(p, Surface::Mosaic), g = W(p, Surface::Gloss);
  Paint(w, look.floor.t);
  Paint(n, look.line);
  w.a = n.a = 0;
  // z leads down
  Base b = Hanging(f.at, 0, f.n, .3);
  const double half = f.w / 2, foot = pools::kWater - kDip;
  for (int k = 0; k < f.count; ++k) {
    const double top = pools::kBed * (k + 1) / (f.count + 1), z0 = k * f.run, z1 = z0 + f.run;
    if (top <= foot) break;
    Bar(w, b, -half, foot, z0, half, top, z1, false, 4 | 8 | 16);
    Bar(n, b, -half, top - .05, z1 - .05, half, top + .004, z1 + .003, false, 1 | 2 | 4 | 16); // seen from above, each has a dark edge
  }
  if (!f.rails) return;
  Paint(g, kSteel);
  const double down = f.count * f.run + .10, x = half - .07;
  for (double s : {-1.0, 1.0}) {
    const V3 at[] = {b.At(s * x, 0, -.34), b.At(s * x, .80, -.34), b.At(s * x, .90, -.26), b.At(s * x, .90, -.06), b.At(s * x, .30, down - .06), b.At(s * x, .22, down), b.At(s * x, foot, down)};
    for (int k = 0; k < 6; ++k) Tube(g, at[k], at[k + 1], .021, .021, 8);
    for (int k = 1; k < 6; ++k) Ball(g, at[k], .0212, 8, 4);
    Lathe(g, b.On(s * x, 0, -.34), {{.05, 0}, {.05, .008}, {.022, .016}}, 10);
    const V3 m = b.At(s * x, 0, (down - .36) / 2);
    out.solid.push_back({m.x, m.z, std::atan2(f.n.z, f.n.x), (down + .40) / 2, .03, pools::kBed, .90});
  }
  (void)L;
}

// ------------------------------------------------------------------ columns
void ColumnPiece(ChunkBuild& out, const Level& L, const pools::Column& c) {
  const Look look = LookOf(L, RoomOf(L, c.shape));
  const plan::Shape& s = L.map.shapes[static_cast<size_t>(c.shape)];
  const double floor = L.floor[static_cast<size_t>(c.shape)], foot = std::max(floor, pools::kWater - kDip), high = s.height;
  if (c.sides == 4) return; // its sides are walls
  const Base b = Standing(c.at.x, c.at.z, c.turn);
  const double r = c.r / std::cos(kPi / c.sides);
  const int sides = c.r > .35 ? 18 : 14;
  const bool deep = Hash01(c.shape, 3, 61) < .4;
  Writer w = W(out.main, deep ? Surface::Mosaic : Surface::PoolTile), n = W(out.main, Surface::Mosaic);
  Paint(w, deep ? DecorOf(L, s.zone).deep : look.wall.courses.back().t);
  Paint(n, look.line);
  w.a = n.a = static_cast<float>(look.shimmer * .5);
  // round, and tiled up and round: lengths of it, so that the shade at foot and head has corners to hang on
  const double ys[] = {foot + .16, foot + .5, high - .55, high};
  const float k[] = {.74f, .97f, 1.f, .78f};
  for (int j = 0; j < 3; ++j) for (int i = 0; i < sides; ++i) {
    const double t0 = 2 * kPi * i / sides, t1 = 2 * kPi * (i + 1) / sides, l = 2 * kPi * r / sides;
    const V3 n0 = b.Dir(std::cos(t0), 0, std::sin(t0)), n1 = b.Dir(std::cos(t1), 0, std::sin(t1));
    const V3 q[4] = {Add(b.At(0, ys[j], 0), n0, r), Add(b.At(0, ys[j], 0), n1, r), Add(b.At(0, ys[j + 1], 0), n1, r), Add(b.At(0, ys[j + 1], 0), n0, r)};
    w.Push(q[0], n0, i * l, -ys[j], k[j]);
    w.Push(q[1], n1, (i + 1) * l, -ys[j], k[j]);
    w.Push(q[2], n1, (i + 1) * l, -ys[j + 1], k[j + 1]);
    w.Push(q[3], n0, i * l, -ys[j + 1], k[j + 1]);
    w.Close(q[0], q[1], q[2], Norm(Add(n0, n1)));
  }
  Lathe(n, b, {{r + .012, foot}, {r + .012, foot + .16}, {r, foot + .16}}, sides);
  for (int i = 0; i < c.sides / 2; ++i) out.solid.push_back({c.at.x, c.at.z, c.turn + 2 * kPi * i / c.sides, c.r, c.r * std::tan(kPi / c.sides), floor < 0 ? pools::kBed - .05 : 0, high});
}

// ------------------------------------------------------------------ lamps
void LampPiece(ChunkBuild& out, const Level& L, int index) {
  const plan::Lamp& l = L.map.lamps[static_cast<size_t>(index)];
  if (l.side) return; // a window
  Base b = Standing(l.x, l.z, l.turn);
  b.o.y = L.map.HeightAt({l.x, l.z});
  b = b.Tip(kPi); // y down
  Writer m = W(out.main, Surface::Gloss), g = W(out.main, Surface::ShadeGlass);
  const double r = .15;
  LensRef ref;
  ref.fixture = index;
  ref.first = static_cast<uint32_t>(g.b.Verts());
  Lathe(g, b, {{r * .88, .030}, {r * .80, .062}, {r * .55, .088}, {r * .28, .098}, {0, .100}}, 16);
  ref.count = static_cast<uint32_t>(g.b.Verts()) - ref.first;
  out.cold.push_back(ref);
  Paint(m, {.70f, .70f, .66f});
  Lathe(m, b, {{r, 0}, {r, .040}, {r * .95, .050}, {r * .88, .050}, {r * .86, .030}}, 16);
}

// ------------------------------------------------------------------ what stands about: +z is towards the wall behind it
struct Maker : Stock {
  const Decor& d;
  Maker(Piece& piece, const plan::Prop& prop, const Decor& decor, double floor) : Stock(piece, prop, decor.cloth), d(decor) { b.o.y = floor; }
  void Slats(double x0, double x1, double z0, double z1, double y, int n, Tint t) {
    Writer w = Of(Surface::Wood, t);
    const double step = (z1 - z0) / n;
    for (int k = 0; k < n; ++k) Bar(w, b, x0, y, z0 + step * k + .008, x1, y + .028, z0 + step * (k + 1) - .008, false, 0);
  }
  void Bench() {
    Writer t = Of(Surface::PoolTile, kCream, .92);
    for (double s : {-1.0, 1.0}) Bar(t, b, s * (u - .30) - .10, 0, -v + .06, s * (u - .30) + .10, .40, v - .04, true, 4);
    Slats(-u, u, -v, v, .40, 5, {.60f, .46f, .30f});
  }
  void Lounger() { // it lies along z, its head towards +z
    Writer m = Of(Surface::Gloss, kWhite, .95), c = Of(Surface::Cloth, d.cloth);
    const double up = .30, knee = .28, rise = r.Range(.22, .62);
    for (double s : {-1.0, 1.0}) {
      const double x = s * (u - .03);
      Tube(m, b.At(x, up, -v + .02), b.At(x, up, knee), .014, .014, 6);
      Tube(m, b.At(x, up, knee), b.At(x, up + rise * .72, v - .06), .014, .014, 6);
      for (double z : {-v + .22, knee}) Tube(m, b.At(x, 0, z), b.At(x, up, z), .013, .013, 6);
      Tube(m, b.At(x, up + rise * .5, .28 + (v - .34) * .7), b.At(x, 0, v - .16), .011, .011, 6);
    }
    for (double z : {-v + .02, knee}) Tube(m, b.At(-u + .03, up, z), b.At(u - .03, up, z), .014, .014, 6);
    Tube(m, b.At(-u + .03, up + rise * .72, v - .06), b.At(u - .03, up + rise * .72, v - .06), .014, .014, 6);
    Sheet(c, {b.At(-u + .05, up + .004, -v + .03), b.At(u - .05, up + .004, -v + .03), b.At(u - .05, up + .004, knee), b.At(-u + .05, up + .004, knee)});
    Sheet(c, {b.At(-u + .05, up + .004, knee), b.At(u - .05, up + .004, knee), b.At(u - .05, up + rise * .72 + .004, v - .07), b.At(-u + .05, up + rise * .72 + .004, v - .07)});
  }
  void Chair() { // moulded in one piece
    Writer c = Of(Surface::Gloss, r.Chance(.8) ? kWhite : d.cloth, r.Range(.86, 1));
    for (double sx : {-1.0, 1.0}) for (double sz : {-1.0, 1.0}) Bar(c, b, sx * (u - .05) - .022, 0, sz * (v - .06) - .022, sx * (u - .05) + .022, .43, sz * (v - .06) + .022, true, 4 | 8);
    Soft(c, b, -u + .02, .425, -v + .02, u - .02, .455, v - .03, .010);
    for (int k = 0; k < 5; ++k) { const double x = -u + .06 + (o.w - .12) * (k + .5) / 5; Bar(c, b, x - .034, .455, v - .055, x + .034, .77, v - .035, true, 4 | 8); }
    Bar(c, b, -u + .04, .765, v - .065, u - .04, .80, v - .025, false, 0);
    for (double s : {-1.0, 1.0}) { Bar(c, b, s * (u - .035) - .025, .635, -v + .05, s * (u - .035) + .025, .655, v - .04, false, 0); Bar(c, b, s * (u - .035) - .018, .455, -v + .06, s * (u - .035) + .018, .635, -v + .10, true, 4 | 8); }
  }
  void Stack() { // floats of foam, one on the other
    static const Tint all[] = {{.10f, .30f, .52f}, {.72f, .58f, .16f}, {.58f, .16f, .12f}, {.80f, .78f, .72f}};
    const int n = std::max(2, static_cast<int>(o.h / .055));
    for (int k = 0; k < n; ++k) {
      Writer c = Of(Surface::Plaster, all[r.Int(4)], r.Range(.8, 1));
      const double x = r.Range(-.03, .03), a = r.Range(-.08, .08);
      Base q = b.On(x, k * .055, 0).Turned(a);
      Soft(c, q, -u + .05, 0, -v + .05, u - .05, .050, v - .05, .012);
    }
  }
  void Shower() {
    Writer m = Of(Surface::Gloss, kSteel), t = Of(Surface::Mosaic, d.line), k = Of(Surface::Louvre, {.30f, .32f, .32f});
    t.a = 0;
    Bar(t, b, -u, 0, -v, u, .02, v, false, 4);
    Face(k, {b.At(-.12, .0215, -.12), b.At(.12, .0215, -.12), b.At(.12, .0215, .12), b.At(-.12, .0215, .12)}, {0, 1, 0}, {0, 0, .24, 0, .24, .24, 0, .24}, {1, 1, 1, 1});
    Tube(m, b.At(0, .95, v - .03), b.At(0, 2.16, v - .03), .012, .012, 8);
    Tube(m, b.At(0, 2.16, v - .03), b.At(0, 2.20, .06), .012, .012, 8);
    Ball(m, b.At(0, 2.16, v - .03), .013, 8, 4);
    Lathe(m, b.On(0, 2.10, .05), {{.075, 0}, {.075, .012}, {.030, .040}, {.014, .10}}, 14);
    Disc(m, b.At(0, 2.0995, .05), {0, -1, 0}, .075, 14);
    Lathe(m, b.On(0, .95, v - .03).Tip(-kPi / 2), {{.045, -.03}, {.045, .02}, {.025, .035}, {0, .04}}, 12);
  }
  void Block() { // to dive from: its lower edge is towards the water
    Writer t = Of(Surface::PoolTile, kCream), s = Of(Surface::Mosaic, d.line), m = Of(Surface::Gloss, kSteel), k = Of(Surface::Plate, kWhite);
    t.a = s.a = 0;
    Bar(t, b, -u + .02, 0, -v + .02, u - .02, .54, v - .02, true, 4 | 8);
    Bar(s, b, -u, .54, -v, u, .60, v, false, 0);
    for (double q : {-1.0, 1.0}) Tube(m, b.At(q * (u - .06), .40, v), b.At(q * (u - .06), .40, v + .05), .012, .012, 6);
    Tube(m, b.At(-u + .06, .40, v + .05), b.At(u - .06, .40, v + .05), .014, .014, 8);
    Cell(k, b.At(0, .30, -v + .0195), b.Dir(-.055, 0, 0), b.Dir(0, -.09, 0), b.Dir(0, 0, -1), kMarkDigits + 1 + static_cast<int>(o.look % 8), kMarkCols, kMarkRows, .72, .92);
  }
  void Clock() {
    Writer g = Of(Surface::Gloss, kIron), f = Of(Surface::Plaster, kWhite), h = Of(Surface::Gloss, {.05f, .05f, .05f});
    const double rad = .40, y = 2.02;
    const Base q = Fore(0, y, v - .004), out = q.Tip(kPi / 2);
    Lathe(g, out, {{rad, 0}, {rad, .04}, {rad * .95, .05}, {rad * .92, .03}}, 28);
    Disc(f, q.At(0, 0, .031), q.z, rad * .93, 28);
    for (int i = 0; i < 12; ++i) { const double w = i % 3 ? .008 : .016; Bar(h, q.Roll(-i * kPi / 6), -w, rad * .74, .031, w, rad * .88, .034, true, 1 | 2 | 4 | 8 | 16); }
    const double a = r.Range(0, 2 * kPi); // each has stopped at a time of its own
    const auto Hand = [&](double t, double l, double w, double z) { Bar(h, q.Roll(-t), -w, -l * .2, z, w, l, z + .003, true, 16); };
    Hand(a, rad * .5, .014, .036);
    Hand(std::fmod(a * 12, 2 * kPi), rad * .8, .009, .042);
  }
  void Ladder() { // up a wall, to nowhere
    Writer m = Of(Surface::Gloss, kSteel);
    const double z = v - .12, foot = pools::kWater - kDip - b.o.y;
    for (double s : {-1.0, 1.0}) {
      Tube(m, b.At(s * (u - .03), foot, z), b.At(s * (u - .03), o.h, z), .019, .019, 8);
      Tube(m, b.At(s * (u - .03), o.h, z), b.At(s * (u - .03), o.h, v), .019, .019, 8);
      Ball(m, b.At(s * (u - .03), o.h, z), .0195, 8, 4);
      Tube(m, b.At(s * (u - .03), .95, z), b.At(s * (u - .03), .95, v), .012, .012, 6);
    }
    for (double y = foot + .12; y < o.h - .1; y += .28) Bar(m, b, -u + .03, y, z - .035, u - .03, y + .022, z + .035, false, 0);
  }
  void Ring() { // for swimming; nobody is in it
    static const Tint all[] = {{.78f, .20f, .13f}, {.86f, .62f, .16f}, {.16f, .40f, .55f}};
    Writer c = Of(Surface::Gloss, all[r.Int(3)]), e = Of(Surface::Gloss, kWhite);
    constexpr int round = 20, about = 10;
    const double R = u - .11, t = .11;
    b.o.y = pools::kWater + .05;
    for (int i = 0; i < round; ++i) for (int j = 0; j < about; ++j) {
      const auto At = [&](int a, int k, V3& n) { const double x = 2 * kPi * a / round, y = 2 * kPi * k / about; n = b.Dir(std::cos(x) * std::cos(y), std::sin(y), std::sin(x) * std::cos(y)); return b.At((R + t * std::cos(y)) * std::cos(x), t * std::sin(y), (R + t * std::cos(y)) * std::sin(x)); };
      V3 q[4], n[4];
      for (int k = 0; k < 4; ++k) q[k] = At(i + (k == 1 || k == 2), j + (k > 1), n[k]);
      Writer& w = i % 5 == 0 ? e : c;
      for (int k = 0; k < 4; ++k) w.Push(q[k], n[k], (i + (k == 1 || k == 2)) * .1, (j + (k > 1)) * .06);
      w.Close(q[0], q[1], q[2], Norm(Add(Add(n[0], n[1]), Add(n[2], n[3]))));
    }
  }
  void Rope() { // floats on a line, across a basin
    Writer c = Of(Surface::Gloss, {.62f, .14f, .10f}), e = Of(Surface::Gloss, kWhite);
    b.o.y = pools::kWater + .012;
    const int n = static_cast<int>(o.w / .15);
    for (int k = 0; k < n; ++k) { const double x = -u + o.w * (k + .5) / n; Tube(k / 6 % 2 ? e : c, b.At(x - .062, 0, 0), b.At(x + .062, 0, 0), .040, .040, 6); for (double s : {-1.0, 1.0}) Disc(k / 6 % 2 ? e : c, b.At(x + s * .062, 0, 0), b.Dir(s, 0, 0), .040, 6); }
  }
  void Bin() { Writer m = Of(Surface::Gloss, {.40f, .42f, .40f}), k = Of(Surface::Gloss, kIron); Lathe(m, b, {{u * .82, 0}, {u * .95, .66}, {u * .98, .70}, {u * .80, .76}, {u * .42, .79}}, 16); Disc(k, b.At(0, .7905, 0), {0, 1, 0}, u * .42, 16); }
  void Locker() {
    Writer m = Of(Surface::Gloss, d.deep, 1.0), l = Of(Surface::Louvre, d.deep, .8), k = Of(Surface::Plate, kWhite);
    Bar(m, b, -u, .10, -v + .02, u, o.h, v, true, 16);
    Bar(m, b, -u + .02, 0, -v + .06, u - .02, .10, v, true, 8 | 16);
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 2; ++j) {
      const double w = o.w / 3, x = -u + w * (i + .5), y0 = j ? 1.02 : .13, y1 = j ? o.h - .03 : 1.00;
      if (r.Chance(.12)) { Writer dark = Of(Surface::Gloss, kIron); Bar(dark, b, x - w / 2 + .012, y0, -v + .016, x + w / 2 - .012, y1, -v + .0195, true, 1 | 2 | 4 | 8 | 32); continue; }
      Bar(m, b, x - w / 2 + .008, y0, -v, x + w / 2 - .008, y1, -v + .021, true, 32);
      Face(l, {b.At(x - w * .28, y1 - .16, -v - .001), b.At(x + w * .28, y1 - .16, -v - .001), b.At(x + w * .28, y1 - .06, -v - .001), b.At(x - w * .28, y1 - .06, -v - .001)}, b.Dir(0, 0, -1), {0, 0, w * .56, 0, w * .56, -.10, 0, -.10}, {1, 1, 1, 1});
      Cell(k, b.At(x, y1 - .23, -v - .0012), b.Dir(-.022, 0, 0), b.Dir(0, -.032, 0), b.Dir(0, 0, -1), kMarkDigits + r.Int(10), kMarkCols, kMarkRows, .72, .92);
    }
  }
};
void Furnish(ChunkBuild& out, const Level& L, const plan::Prop& o) {
  const double floor = L.floor[static_cast<size_t>(o.shape)];
  Maker m(out.main, o, DecorOf(L, L.map.shapes[static_cast<size_t>(o.shape)].zone), floor);
  switch (static_cast<Thing>(o.kind)) {
    case Thing::Bench: m.Bench(); break;
    case Thing::Lounger: m.Lounger(); break;
    case Thing::Chair: m.Chair(); break;
    case Thing::Stack: m.Stack(); break;
    case Thing::Shower: m.Shower(); return; // one walks through it
    case Thing::Block: m.Block(); break;
    case Thing::Clock: m.Clock(); return;
    case Thing::Ladder: m.Ladder(); break;
    case Thing::Tube: m.Ring(); return;
    case Thing::Rope: m.Rope(); return;
    case Thing::Bin: m.Bin(); break;
    case Thing::Locker: m.Locker(); break;
  }
  const size_t from = out.solid.size();
  ThingSolid(out, o, o.kind == static_cast<int>(Thing::Bin));
  for (size_t k = from; k < out.solid.size(); ++k) { out.solid[k].y0 += floor; out.solid[k].y1 += floor; }
}

} // namespace

ChunkBuild BuildPoolsChunk(const Level& L, int chunk) {
  ChunkBuild out;
  out.chunk = chunk;
  out.lens[0] = out.lens[1] = Surface::ShadeGlass;
  const plan::Chunk& c = L.map.chunks[static_cast<size_t>(chunk)];
  const pools::Dressing& d = L.dressing[static_cast<size_t>(chunk)];
  Tagger tag{out.main, L};
  for (int k : c.shapes) {
    const plan::Shape& s = L.map.shapes[static_cast<size_t>(k)];
    if (s.solid) continue;
    const int room = RoomOf(L, k);
    Look f = LookOf(L, room);
    const double floor = L.floor[static_cast<size_t>(k)];
    f.ceiling.a = static_cast<float>(f.shimmer);
    const double turn = s.kind == pools::Folded ? 0 : L.zones[static_cast<size_t>(s.zone)].turn;
    LayFlat(out.main, L.map, k, s.kind == pools::Folded, f.floor, f.ceiling, turn, nullptr, floor >= pools::kWater ? floor : kNoFloor);
    if (floor < pools::kWater) LayWater(out.main, L, k, room, f);
    tag.To(room);
  }
  for (int k : c.sides) {
    const plan::Side& s = L.map.sides[static_cast<size_t>(k)];
    const int beyond = L.map.TopAt((s.a + s.b) * .5 - s.n * .02);
    const int column = beyond >= 0 ? L.columnOf[static_cast<size_t>(beyond)] : -1;
    if (column >= 0 && L.columns[static_cast<size_t>(column)].sides != 4) continue; // that one is round
    const int room = RoomOf(L, s.shape);
    Look f = LookOf(L, room);
    const double floor = L.floor[static_cast<size_t>(s.shape)];
    if (s.shape != room) { // a step or a basin at the wall
      f.wall.foot = std::max(floor, pools::kWater - kDip);
      f.wall.solid = floor < 0 ? pools::kBed - .05 : 0;
    }
    const size_t from[2] = {out.main.surf[static_cast<size_t>(Surface::PoolTile)].Verts(), out.main.surf[static_cast<size_t>(Surface::Mosaic)].Verts()};
    DressWall(out, L.map, k, f.wall, HolesOf(L, s), L.map.shapes[static_cast<size_t>(s.shape)].kind == pools::Folded);
    // the light the water throws at it fades on the way up
    for (int e = 0; e < 2; ++e) { Buffer& b = out.main.surf[static_cast<size_t>(e ? Surface::Mosaic : Surface::PoolTile)]; for (size_t v = from[e]; v < b.Verts(); ++v) b.col[v * 4 + 3] = static_cast<float>(f.shimmer * std::min(1.0, std::max(.25, 1 - .3 * (b.pos[v * 3 + 1] - pools::kWater)))); }
    tag.To(room);
  }
  for (int k : d.columns) { ColumnPiece(out, L, L.columns[static_cast<size_t>(k)]); tag.To(RoomOf(L, L.columns[static_cast<size_t>(k)].shape)); }
  for (int k : d.edges) { const int room = RoomOf(L, L.edges[static_cast<size_t>(k)].shape); EdgePiece(out.main, L, L.edges[static_cast<size_t>(k)], LookOf(L, room).line); tag.To(room); }
  for (int k : d.flights) { const int room = RoomOf(L, L.flights[static_cast<size_t>(k)].shape); FlightPiece(out, L, L.flights[static_cast<size_t>(k)], LookOf(L, room)); tag.To(room); }
  for (int k : c.props) { const plan::Prop& o = L.map.props[static_cast<size_t>(k)]; Furnish(out, L, o); tag.To(RoomOf(L, o.shape)); }
  for (int k : c.lamps) LampPiece(out, L, k);
  for (int k : d.openings) Arch(out.main, L, L.openings[static_cast<size_t>(k)]);
  for (int k : d.windows) WindowPiece(out.main, L, k);
  tag.To(-1);
  for (int k : d.slabs) { const pools::Slab& s = L.slabs[static_cast<size_t>(k)]; const bool under = s.top < pools::kBed; out.solid.push_back({s.at.x, s.at.z, s.turn, s.hu, s.hv, under ? -3.2 : pools::kBed - .05, s.top}); }
  // the rails of the steps that lead on: they come up out of the water and go down into it
  const P2 in{std::cos(L.door.turn), std::sin(L.door.turn)}, at{L.door.x, L.door.z};
  if (const int s = L.map.FloorAt(at + in * .1); s >= 0 && L.map.ChunkOf(s) == chunk) {
    const Base b = Hanging(at, 0, in, .2);
    Writer g = W(out.main, Surface::Gloss);
    Paint(g, kSteel, 1.2);
    const double foot = pools::kWater - kDip, slope = pools::kRise / pools::kDownRun, x = L.door.w / 2 + .03;
    for (double s2 : {-1.0, 1.0}) {
      const double end = (.42 - foot) / slope;
      const V3 q[] = {b.At(s2 * x, foot, -.42), b.At(s2 * x, .36, -.42), b.At(s2 * x, .44, -.34), b.At(s2 * x, .44, -.06), b.At(s2 * x, foot, end)};
      for (int k = 0; k < 4; ++k) Tube(g, q[k], q[k + 1], .024, .024, 10);
      for (int k = 1; k < 4; ++k) Ball(g, q[k], .0243, 10, 4);
      Tube(g, b.At(s2 * x, foot, .8), b.At(s2 * x, .44 - .86 * slope, .8), .018, .018, 8);
      const V3 m = b.At(s2 * x, 0, (end - .42) / 2);
      out.solid.push_back({m.x, m.z, L.door.turn, (end + .48) / 2, .03, pools::kBed, .46});
    }
    tag.To(-1);
  }
  return out;
}

std::vector<TurnedBox> PoolsGround(const Level& L) {
  // the steps down stand square to the map
  const P2 in{std::cos(L.door.turn), std::sin(L.door.turn)}, at{L.door.x, L.door.z}, end = at + in * (pools::kDown * pools::kDownRun), side = plan::Left(in) * (L.door.w / 2);
  double x0 = 1e9, z0 = 1e9, x1 = -1e9, z1 = -1e9;
  for (P2 q : {at + side, at - side, end + side, end - side}) { x0 = std::min(x0, q.x); z0 = std::min(z0, q.z); x1 = std::max(x1, q.x); z1 = std::max(z1, q.z); }
  std::vector<TurnedBox> out;
  const auto Add4 = [&](double a0, double b0, double a1, double b1) { out.push_back({(a0 + a1) / 2, (b0 + b1) / 2, 0, (a1 - a0) / 2, (b1 - b0) / 2, -3.4, pools::kBed}); };
  Add4(-5, -5, L.map.w + 5, z0);
  Add4(-5, z1, L.map.w + 5, L.map.d + 5);
  Add4(-5, z0, x0, z1);
  Add4(x1, z0, L.map.w + 5, z1);
  return out;
}

} // namespace mesh
} // namespace yr
