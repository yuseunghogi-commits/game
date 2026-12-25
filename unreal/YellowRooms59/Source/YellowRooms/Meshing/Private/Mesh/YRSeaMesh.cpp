#include "Mesh/YRSeaMesh.h"

#include "YRDressing.h"
#include "YRMeshParts.h"
#include "YRPlanMeshParts.h"

#include <algorithm>
#include <cmath>

namespace yr {
namespace mesh {

using namespace parts;
using namespace sea;
using plan::P2;

// ---------------------------------------------------------------------------------------------------- the light

void Daylight::Take(const Level& l) {
  top = l.high;
  std::vector<Upright> all;
  Solids(l, all);
  constexpr double kStep = kSize / kGrid;
  for (const Upright& u : all) {
    if (std::min(u.hx, u.hz) < .2) continue; // too thin to darken anything
    const double far = std::hypot(u.hx, u.hz);
    for (double x = std::floor((u.x - far) / kStep) * kStep; x <= u.x + far; x += kStep)
      for (double z = std::floor((u.z - far) / kStep) * kStep; z <= u.z + far; z += kStep) {
        const P2 q = In({x + kStep / 2, z + kStep / 2});
        float& t = top[static_cast<size_t>(std::min(kGrid - 1, static_cast<int>(q.z / kStep))) * kGrid + static_cast<size_t>(std::min(kGrid - 1, static_cast<int>(q.x / kStep)))];
        if (u.y0 < static_cast<double>(t) + .6 && foot::Apart(u, x, z) <= 0) t = std::max(t, static_cast<float>(u.y1));
      }
  }
}
double Daylight::Top(double x, double z) const {
  const double u = x * kGrid / kSize, v = z * kGrid / kSize;
  int i = static_cast<int>(std::floor(u + .5)) % kGrid, j = static_cast<int>(std::floor(v + .5)) % kGrid;
  if (i < 0) i += kGrid;
  if (j < 0) j += kGrid;
  return static_cast<double>(top[static_cast<size_t>(j) * kGrid + static_cast<size_t>(i)]);
}
drift::V3 Daylight::At(drift::V3 p, drift::V3 n, drift::V3* led) const {
  static const double way[8][2] = {{1, 0}, {.7071, .7071}, {0, 1}, {-.7071, .7071}, {-1, 0}, {-.7071, -.7071}, {0, -1}, {.7071, -.7071}};
  static const double reach[6] = {.45, .95, 1.8, 3.4, 6.0, 10.5};
  const double x = p.x + n.x * .3, z = p.z + n.z * .3, y = p.y + .04;
  double open = 0, all = 0;
  for (const auto& d : way) {
    const double w = std::max(0.0, 1 + 1.3 * (n.x * d[0] + n.z * d[1]));
    if (w <= 0) continue;
    double most = 0;
    for (double r : reach) most = std::max(most, (Top(x + d[0] * r, z + d[1] * r) - y) / r);
    open += w * (1 - most * most / (1 + most * most));
    all += w;
  }
  open = all > 0 ? open / all : 1;
  const double up = .5 + .5 * n.y, flat = std::hypot(from.x, from.z), rise = from.y / flat;
  double hid = -9;
  for (double r : {.5, 1.0, 1.8, 3.0, 5.0, 8.0, 12.0}) hid = std::max(hid, (Top(x + from.x / flat * r, z + from.z / flat * r) - y) / r);
  const double lit = std::max(0.0, std::min(1.0, (rise - hid) / .55 + .5)), face = std::max(0.0, n.x * from.x + n.y * from.y + n.z * from.z);
  const double ground = (1 - up) * .33 * (.35 + .65 * open), a = up * open + ground, b = lit * face;
  if (led) *led = *led + from * (glow::Tone(sun) * lit * std::min(1.0, face / .12)) + drift::V3{0, .5 * glow::Tone(sky) * (open - .33 * (.35 + .65 * open)), 0};
  return {sky.x * a + sun.x * b, sky.y * a + sun.y * b, sky.z * a + sun.z * b};
}
namespace {
/** How much of the light `l` comes straight from the sun or a lamp, by what led it there. */
float BySun(drift::V3 led, drift::V3 l) { return static_cast<float>(std::min(1.0, std::sqrt(drift::Dot(led, led)) / std::max(1e-6, glow::Tone(l)))); }
/** Salt and years take the colour out of wood, and the red out of rust. */
void Bleach(Piece& p) {
  for (float& c : p.surf[static_cast<size_t>(Surface::Timber)].col) c = std::min(1.f, c);
  const auto by = [&](Surface s, float r, float g, float b) { std::vector<float>& c = p.surf[static_cast<size_t>(s)].col; for (size_t k = 0; k + 3 < c.size(); k += 4) { c[k] *= r; c[k + 1] *= g; c[k + 2] = std::min(1.f, c[k + 2] * b); } };
  by(Surface::Timber, .80f, 1.f, 1.42f);
  by(Surface::RustMetal, .78f, 1.02f, 1.22f);
}
} // namespace
void Daylit(Piece& p, const Daylight& day, double longest) {
  Bleach(p);
  Settle(p);
  for (int s = 0; s < kSurfaces; ++s) {
    Buffer& b = p.surf[static_cast<size_t>(s)];
    if (b.Empty()) continue;
    Refine(b, longest);
    b.sun.resize(b.Verts() * 4);
    b.way.resize(b.Verts() * 3);
    const bool lamp = IsLens(static_cast<Surface>(s));
    for (size_t k = 0; k < b.Verts(); ++k) {
      const drift::V3 n{b.nrm[k * 3], b.nrm[k * 3 + 1], b.nrm[k * 3 + 2]};
      drift::V3 led;
      const drift::V3 l = lamp ? drift::V3{85, 85, 85} : day.At({b.pos[k * 3], b.pos[k * 3 + 1], b.pos[k * 3 + 2]}, n, &led);
      const drift::V3 way = lamp ? drift::V3{} : WayOf(led, n, l);
      for (int c = 0; c < 3; ++c) b.way[k * 3 + static_cast<size_t>(c)] = static_cast<float>(way[c]);
      b.sun[k * 4] = static_cast<float>(l.x);
      b.sun[k * 4 + 1] = static_cast<float>(l.y);
      b.sun[k * 4 + 2] = static_cast<float>(l.z);
      b.sun[k * 4 + 3] = lamp ? 0.f : BySun(led, l);
    }
  }
}

namespace {

double Ease(double t) { t = std::max(0.0, std::min(1.0, t)); return t * t * (3 - 2 * t); }
Tint Between(Tint a, Tint b, double t) { const float k = static_cast<float>(std::max(0.0, std::min(1.0, t))); return {a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k}; }
double Length(V3 a) { return std::sqrt(Dot(a, a)); }

/** A skin over nu x nv points, shaded round; its front is where (along u) x (along v) points. `seen`: something about a point (its colour). */
void Skin(Writer& w, const std::vector<V3>& at, int nu, int nv, const std::function<void(V3)>& seen = {}, bool closed = false) {
  const uint32_t first = static_cast<uint32_t>(w.b.Verts());
  const auto P = [&](int i, int j) { return at[static_cast<size_t>(j) * static_cast<size_t>(nu) + static_cast<size_t>(i)]; };
  std::vector<double> along(static_cast<size_t>(nu), 0), up(static_cast<size_t>(nv), 0);
  const int mj = nv / 2, mi = nu / 2;
  for (int i = 1; i < nu; ++i) along[static_cast<size_t>(i)] = along[static_cast<size_t>(i - 1)] + Length(Sub(P(i, mj), P(i - 1, mj)));
  for (int j = 1; j < nv; ++j) up[static_cast<size_t>(j)] = up[static_cast<size_t>(j - 1)] + Length(Sub(P(mi, j), P(mi, j - 1)));
  for (int j = 0; j < nv; ++j)
    for (int i = 0; i < nu; ++i) {
      const int i0 = i ? i - 1 : closed ? nu - 2 : 0, i1 = i + 1 < nu ? i + 1 : closed ? 1 : nu - 1;
      V3 n = Cross(Sub(P(i1, j), P(i0, j)), Sub(P(i, std::min(j + 1, nv - 1)), P(i, std::max(j - 1, 0))));
      const double l = Length(n);
      n = l > 1e-9 ? V3{n.x / l, n.y / l, n.z / l} : V3{0, 1, 0};
      if (seen) seen(P(i, j));
      w.Push(P(i, j), n, along[static_cast<size_t>(i)], -up[static_cast<size_t>(j)]);
    }
  for (int j = 0; j + 1 < nv; ++j)
    for (int i = 0; i + 1 < nu; ++i) {
      const uint32_t a = first + static_cast<uint32_t>(j * nu + i), b = a + 1, c = a + static_cast<uint32_t>(nu), d = c + 1;
      const auto put = [&](uint32_t p, uint32_t q, uint32_t r) {
        const auto v = [&](uint32_t k) { return V3{w.b.pos[k * 3], w.b.pos[k * 3 + 1], w.b.pos[k * 3 + 2]}; };
        if (Length(Cross(Sub(v(q), v(p)), Sub(v(r), v(p)))) > 1e-9) w.b.idx.insert(w.b.idx.end(), {p, q, r});
      };
      put(a, b, d);
      put(a, d, c);
    }
}
constexpr Tint kWeed{.13f, .15f, .09f};
V3 Times(V3 a, double k) { return {a.x * k, a.y * k, a.z * k}; }
V3 Unit1(V3 a) { const double l = Length(a); return l > 1e-12 ? Times(a, 1 / l) : V3{0, 1, 0}; }
/** Lumps in space, -1 to 1, about 1 across. */
double Lumps(V3 p, uint32_t seed) {
  const double f[3] = {std::floor(p.x), std::floor(p.y), std::floor(p.z)}, u = Ease(p.x - f[0]), v = Ease(p.y - f[1]), t = Ease(p.z - f[2]);
  const auto at = [&](int i, int j, int k) {
    const uint32_t h = Hash(static_cast<uint32_t>(static_cast<int>(f[0]) + i + 64) | static_cast<uint32_t>(static_cast<int>(f[1]) + j + 64) << 8 | static_cast<uint32_t>(static_cast<int>(f[2]) + k + 64) << 16, seed, 941);
    return h / 2147483648.0 - 1;
  };
  const auto row = [&](int j, int k) { return at(0, j, k) + (at(1, j, k) - at(0, j, k)) * u; };
  const auto sheet = [&](int k) { return row(0, k) + (row(1, k) - row(0, k)) * v; };
  const double near = sheet(0), far = sheet(1);
  return near + (far - near) * t;
}
/** In a sharp cleft one slope cannot stand for all that meets there: a face that disagrees with it gets a corner of its own. From index `from` on. */
void Agree(Buffer& b, size_t from) {
  for (size_t t = from; t < b.idx.size(); t += 3) {
    const auto corner = [&](size_t k) { const size_t v = b.idx[t + k] * 3; return V3{b.pos[v], b.pos[v + 1], b.pos[v + 2]}; };
    const V3 c0 = corner(0), c1 = corner(1), c2 = corner(2);
    V3 f = Cross(Sub(c1, c0), Sub(c2, c0));
    const double fl = Length(f);
    if (fl < 1e-9) continue;
    f = Times(f, 1 / fl);
    for (size_t k = 0; k < 3; ++k) {
      const size_t v = b.idx[t + k], n = b.Verts();
      const V3 q{b.nrm[v * 3], b.nrm[v * 3 + 1], b.nrm[v * 3 + 2]};
      if (Dot(f, q) > .03) continue;
      const auto copy = [&](std::vector<float>& a, size_t each) { if (a.size() == n * each) for (size_t c = 0; c < each; ++c) { const float x = a[v * each + c]; a.push_back(x); } };
      copy(b.uv0, 2); copy(b.uv1, 2); copy(b.col, 4); copy(b.sun, 4); copy(b.nrm, 3); copy(b.pos, 3);
      const V3 s = Unit1(Add(q, f, 1.3));
      b.nrm[n * 3] = static_cast<float>(s.x); b.nrm[n * 3 + 1] = static_cast<float>(s.y); b.nrm[n * 3 + 2] = static_cast<float>(s.z);
      b.idx[t + k] = static_cast<uint32_t>(n);
    }
  }
}
/** A stone as the sea leaves it: flat where it broke, worn round where those sides meet, dented and rough, with weed and wet low down on it. */
void Stone(Writer& w, const Base& b, double rx, double ry, double rz, uint32_t seed, Tint t) {
  constexpr int kSides = 14;
  Rng r(Hash(seed, 17, 931));
  const double worn = r.Range(13, 34); // the higher, the sharper its edges
  V3 side[kSides];
  double off[kSides];
  for (int k = 0; k < kSides; ++k) { // spread over a ball, each a little out of place
    const double y = 1 - 2 * (k + .5) / kSides, a = 2.39996 * k, s = std::sqrt(1 - y * y), jx = r.Range(-.42, .42), jy = r.Range(-.42, .42), jz = r.Range(-.42, .42);
    side[k] = Unit1(V3{s * std::cos(a) + jx, y + jy, s * std::sin(a) + jz});
    off[k] = r.Range(.66, 1.0);
  }
  const auto at = [&](V3 d) { // from its middle to its skin along d
    double sum = std::pow(.95, worn);
    for (int k = 0; k < kSides; ++k) { const double c = Dot(d, side[k]) / off[k]; if (c > .4) sum += std::pow(c, worn); }
    const double chip = Lumps(Times(d, 4.3), seed + 3), l = std::pow(sum, -1 / worn) * (1 + .050 * Lumps(Times(d, 2.6), seed) + .026 * Lumps(Times(d, 6.1), seed + 1) + .011 * Lumps(Times(d, 14.5), seed + 4) - .055 * Ease((chip - .42) / .16));
    return V3{d.x * l * rx, d.y * l * ry, d.z * l * rz};
  };
  const double big = std::max(rx, std::max(ry, rz)), px = r.Range(0, 1.5), pz = r.Range(0, 1.5);
  const int n = big > .40 ? 14 : big > .24 ? 11 : big > .16 ? 7 : 5;
  const double reach = .55 / n; // over which its slope is taken
  static const V3 out[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}, over[6] = {{0, 0, 1}, {0, 0, 1}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}}, up[6] = {{0, 1, 0}, {0, 1, 0}, {0, 0, 1}, {0, 0, 1}, {0, 1, 0}, {0, 1, 0}};
  const float damp = w.a;
  const size_t from = w.b.idx.size();
  for (int f = 0; f < 6; ++f) { // a cube blown up to a ball: no point where everything meets
    const auto way = [&](int i, int j) { return Unit1(Add(Add(out[f], over[f], std::tan((2.0 * i / n - 1) * kPi / 4)), up[f], std::tan((2.0 * j / n - 1) * kPi / 4))); };
    double across[24] = {0}, down[24] = {0}; // measured along its skin, or the picture would be drawn out towards the edges of each side
    for (int k = 1; k <= n; ++k) {
      across[k] = across[k - 1] + Length(Sub(at(way(k, n / 2)), at(way(k - 1, n / 2))));
      down[k] = down[k - 1] - Length(Sub(at(way(n / 2, k)), at(way(n / 2, k - 1))));
    }
    for (int j = 0; j <= n; ++j)
      for (int i = 0; i <= n; ++i) {
        const V3 d = way(i, j), p = at(d);
        V3 e = std::fabs(d.y) < .9 ? V3{0, 1, 0} : V3{1, 0, 0};
        e = Unit1(Add(e, d, -Dot(e, d)));
        const auto step = [&](V3 to) { return Sub(at(Unit1(Add(d, to, reach))), at(Unit1(Add(d, to, -reach)))); };
        const V3 g = Cross(d, e), c = Unit1(Cross(step(e), step(g)));
        const V3 m = Dot(c, d) < 0 ? Times(c, -1) : c;
        const double low = 1 - Ease((d.y + .60) / 1.0), rough = .5 + .5 * Lumps(Times(d, 3.3), seed + 2);
        const Tint here = Between(Between(t, kWeed, low * (.25 + .50 * rough)), {.98f, .95f, .88f}, .30 * Ease(d.y) * rough);
        const float k = static_cast<float>(.88 + .12 * rough);
        Paint(w, {here.r * k, here.g * k, here.b * k});
        w.a = static_cast<float>(std::min(1.0, .05 + .75 * low));
        w.Push(b.At(p.x, p.y, p.z), b.Dir(m.x, m.y, m.z), px + f * .37 + across[i], pz + f * .61 + down[j]);
      }
    w.Net(static_cast<size_t>(n + 1), static_cast<size_t>(n + 1));
  }
  Agree(w.b, from);
  w.a = damp;
}
/** What the sea has made of a car (in its own frame): silt up to where it once sank in and on all that lies flat, weed over that, blind panes, and paint that comes off its rust. */
void Drowned(Piece& c, uint32_t look) {
  const uint32_t seed = look * 2654435761u + 5u;
  const auto of = [&](Surface s) -> Buffer& { return c.surf[static_cast<size_t>(s)]; };
  for (const Surface s : {Surface::CarPaint, Surface::CarTrim, Surface::CarGlass, Surface::Cloth, Surface::Gloss}) {
    Buffer& b = of(s);
    for (size_t k = 0; k < b.Verts(); ++k) {
      const V3 q{b.pos[k * 3], b.pos[k * 3 + 1], b.pos[k * 3 + 2]};
      const double up = b.nrm[k * 3 + 1], rough = Lumps(Times(q, 2.1), seed), fine = Lumps(Times(q, 7.3), seed + 1), line = .70 + .16 * rough + .05 * fine;
      const double low = 1 - Ease((q.y - line + .10) / .22), lies = Ease(up * 1.5 + .25 * rough) * (.74 + .20 * fine), runs = .26 + .24 * Lumps({q.x * 9, q.y * .7, q.z * 9}, seed + 2);
      const double much = 1 - (1 - low) * (1 - lies) * (1 - runs), weed = Ease(1 - std::abs(q.y - line - .08) / .24) * (.55 + .40 * fine);
      const Tint silt = Between(Between({.095f, .080f, .056f}, {.215f, .186f, .136f}, .45 + .45 * rough + .25 * up * lies), {.060f, .074f, .034f}, weed);
      float* col = &b.col[k * 4];
      if (s == Surface::CarGlass) { col[0] = silt.r; col[1] = silt.g; col[2] = silt.b; col[3] = static_cast<float>(std::min(.97, .16 + .74 * much + .16 * fine)); continue; }
      const double eaten = s == Surface::CarPaint ? .85 * Ease((Lumps(Times(q, 3.4), seed + 3) + .45 * fine + .25 * low - .12) / .34) : 0;
      const Tint t = Between(Between({col[0], col[1], col[2]}, {.135f, .058f, .026f}, eaten), silt, much);
      const float by = s == Surface::CarPaint ? 1 / .44f : 1; // the picture of painted metal is that much darker than the paint's
      col[0] = std::min(1.f, t.r * by); col[1] = std::min(1.f, t.g * by); col[2] = std::min(1.f, t.b * by);
      if (s == Surface::CarPaint) col[3] = 1; // lets its rust be seen
    }
  }
  Buffer &from = of(Surface::CarPaint), &to = of(Surface::Metal);
  const uint32_t first = static_cast<uint32_t>(to.Verts());
  for (const auto part : {&Buffer::pos, &Buffer::nrm, &Buffer::uv0, &Buffer::uv1, &Buffer::col}) (to.*part).insert((to.*part).end(), (from.*part).begin(), (from.*part).end()); // their pictures are of one size
  for (const uint32_t i : from.idx) to.idx.push_back(first + i);
  from = Buffer{};
}
P2 ChunkAt(int chunk) { return {(chunk % kSeaAcross) * kSeaChunk, (chunk / kSeaAcross) * kSeaChunk}; }
bool Mine(int chunk, P2 p) {
  const P2 q = In(p), o = ChunkAt(chunk);
  return q.x >= o.x && q.x < o.x + kSeaChunk && q.z >= o.z && q.z < o.z + kSeaChunk;
}

// ---------------------------------------------------------------------------------------------------- ships

constexpr int kStations = 13;
/** The hull at a place along it, -1 stern, 1 bow: half its width at the deck, the deck's height, the keel's. */
void Lines(double t, double k, double& half, double& deck, double& keel) {
  const double w = t < .1 ? 1 - .16 * std::pow((.1 - t) / 1.1, 2) : 1 - std::pow((t - .1) / .9, 2.3);
  half = kShipWide / 2 * k * std::max(.02, w);
  deck = (kShipHigh - .35 + .95 * std::pow(std::max(0.0, t + .15), 2) + .25 * std::pow(std::max(0.0, -t - .2), 2)) * k;
  keel = (t > .72 ? 1.9 * std::pow((t - .72) / .28, 1.7) : t < -.8 ? .75 * std::pow((-t - .8) / .2, 1.5) : 0) * k;
}
V3 HullAt(double t, double q, double k) { // q: 0 the keel, 1 the rail
  double half, deck, keel;
  Lines(t, k, half, deck, keel);
  const double full = 1 - .55 * std::max(0.0, t);         // how round the belly is
  const double out = std::pow(std::min(1.0, q * 1.02), .62 - .22 * full) * (1 - .10 * (1 - q));
  return {t * kShipLong / 2 * k + (t > .6 ? (q - .4) * .9 * (t - .6) : 0), keel + (deck + .55 * k - keel) * q, half * out};
}

struct ShipLook { Tint hull, belly, house, trim; };
ShipLook LookOf(uint32_t look) {
  static const Tint hulls[] = {{.10f, .17f, .27f}, {.34f, .09f, .07f}, {.12f, .24f, .19f}, {.55f, .55f, .50f}, {.09f, .10f, .11f}, {.20f, .33f, .38f}};
  static const Tint houses[] = {{.66f, .65f, .58f}, {.58f, .52f, .38f}, {.60f, .63f, .62f}};
  return {hulls[look % kHulls], {.27f, .11f, .08f}, houses[look / 7 % 3], look / 31 % 2 ? Tint{.45f, .24f, .08f} : Tint{.60f, .60f, .55f}};
}

void Ship_(Piece& p, const Ship& s) {
  const double k = s.size;
  const ShipLook c = LookOf(s.look);
  Rng r(Hash(s.look, 3, 932));
  const auto worn = [&](V3 q, double u) { return Hash01(std::floor(q.x * 1.7) + u, std::floor(q.y * 1.7) + std::floor(q.z), 933); };
  // the hull, one side after the other: belly, then paint
  constexpr double kLine = .47;
  for (int side = -1; side <= 1; side += 2) {
    for (int part = 0; part < 2; ++part) {
      Writer w = W(p, part ? Surface::Metal : Surface::RustMetal);
      const double q0 = part ? kLine : 0, q1 = part ? 1 : kLine;
      const int rows = part ? 5 : 6;
      std::vector<V3> at;
      for (int j = 0; j < rows; ++j)
        for (int i = 0; i < kStations * 2 - 1; ++i) {
          const double t = -1 + 2.0 * (side > 0 ? i : kStations * 2 - 2 - i) / (kStations * 2 - 2);
          V3 q = HullAt(t, q0 + (q1 - q0) * j / (rows - 1.0), k);
          q.z *= side;
          at.push_back(q);
        }
      Skin(w, at, kStations * 2 - 1, rows, [&](V3 q) {
        const double rust = worn(q, 0);
        Tint t = part ? (rust > .86 ? Between(c.hull, {.30f, .15f, .08f}, .8) : c.hull) : Between({.40f, .30f, .24f}, {.62f, .42f, .34f}, rust);
        if (q.y < .75 * k) t = Between(t, {.20f, .21f, .15f}, .75); // weed
        Paint(w, t);
      });
    }
    // rubbing strake
    Writer w = W(p, Surface::Timber);
    Paint(w, {.42f, .35f, .27f});
    for (int i = 0; i + 1 < kStations; ++i) {
      V3 a = HullAt(-1 + 2.0 * i / (kStations - 1), .80, k), b = HullAt(-1 + 2.0 * (i + 1) / (kStations - 1), .80, k);
      a.z *= side; b.z *= side;
      Tube(w, a, b, .07 * k, .07 * k, 6);
    }
    // the rail
    Writer rail = W(p, Surface::Timber);
    Paint(rail, {.48f, .43f, .35f});
    for (int i = 0; i + 1 < kStations; ++i) {
      V3 a = HullAt(-1 + 2.0 * i / (kStations - 1), 1, k), b = HullAt(-1 + 2.0 * (i + 1) / (kStations - 1), 1, k);
      a.z *= side; b.z *= side;
      Tube(rail, a, b, .055 * k, .055 * k, 5);
    }
    // the inside of the bulwark
    Writer in = W(p, Surface::Metal);
    Paint(in, c.house, .8);
    for (int i = 0; i + 1 < kStations; ++i) {
      const double t0 = -1 + 2.0 * i / (kStations - 1), t1 = -1 + 2.0 * (i + 1) / (kStations - 1);
      double h0, d0, l0, h1, d1, l1;
      Lines(t0, k, h0, d0, l0);
      Lines(t1, k, h1, d1, l1);
      V3 a = HullAt(t0, 1, k), b = HullAt(t1, 1, k), c0 = HullAt(t0, (d0 - l0) / (d0 + .55 * k - l0), k), c1 = HullAt(t1, (d1 - l1) / (d1 + .55 * k - l1), k); // at the deck the hull is narrower than at the rail
      for (V3* q : {&a, &b, &c0, &c1}) q->z = std::max(0.0, q->z - .05) * side;
      in.Quad({a.x, d0, c0.z}, {b.x, d1, c1.z}, b, a, {0, 0, -static_cast<double>(side)});
    }
  }
  { // the stern
    Writer w = W(p, Surface::Metal);
    Paint(w, c.hull, .9);
    std::vector<V3> at;
    for (int j = 0; j < 5; ++j) for (int i = 0; i < 5; ++i) { V3 q = HullAt(-1, .25 + .75 * j / 4, k); q.z *= -1 + i / 2.0; q.x -= .12 * (1 - std::fabs(i / 2.0 - 1)); at.push_back(q); }
    std::vector<V3> turned;
    for (int j = 0; j < 5; ++j) for (int i = 0; i < 5; ++i) turned.push_back(at[static_cast<size_t>(j * 5 + i)]);
    Skin(w, turned, 5, 5);
  }
  { // the deck
    Writer w = W(p, Surface::Timber);
    for (int i = 0; i + 1 < kStations; ++i) {
      const double t0 = -1 + 2.0 * i / (kStations - 1), t1 = -1 + 2.0 * (i + 1) / (kStations - 1);
      double h0, d0, l0, h1, d1, l1;
      Lines(t0, k, h0, d0, l0);
      Lines(t1, k, h1, d1, l1);
      const double x0 = t0 * kShipLong / 2 * k, x1 = t1 * kShipLong / 2 * k;
      Paint(w, Between({.36f, .33f, .28f}, {.50f, .46f, .39f}, r()));
      w.Quad({x0, d0, -h0}, {x1, d1, -h1}, {x1, d1, h1}, {x0, d0, h0}, {0, 1, 0});
    }
  }
  double half, deck, keel;
  Lines(-.3, k, half, deck, keel);
  Base b;
  b.off = r.Range(0, 5);
  // wheelhouse: aft or forward
  const bool aft = s.look / 3 % 3 != 0;
  const double hx = (aft ? -4.3 : 2.6) * k, hl = 1.35 * k, hw = 1.12 * k, hh = 2.15 * k;
  {
    const Base h = b.On(hx, deck, 0);
    Writer w = W(p, Surface::Metal);
    Paint(w, c.house);
    Bar(w, h, -hl, 0, -hw, hl, hh * .52, hw);
    for (double x : {-hl, -hl * .33, hl * .33, hl}) for (double z : {-hw, hw}) Bar(w, h, std::max(-hl, x - .07), hh * .52, z > 0 ? hw - .08 : -hw, std::min(hl, x + .07), hh * .9, z > 0 ? hw : -hw + .08, true);
    for (double x : {-hl, hl - .08}) for (double z : {-.37, .37}) Bar(w, h, x, hh * .52, z * hw - .04, x + .08, hh * .9, z * hw + .04, true);
    Paint(w, c.trim);
    Bar(w, h, -hl - .16, hh * .9, -hw - .16, hl + .24, hh, hw + .16, false, 0);
    Writer dark = W(p, Surface::CarTrim);
    Paint(dark, {.05f, .06f, .065f});
    Bar(dark, h, -hl + .07, hh * .5, -hw + .07, hl - .07, hh * .9, hw - .07);
    Writer t = W(p, Surface::Timber);
    Paint(t, {.40f, .30f, .20f});
    Bar(t, h, aft ? hl : -hl - .04, .05, -.36, aft ? hl + .04 : -hl, hh * .8, .36, true);
    Writer g = W(p, Surface::RustMetal);
    Paint(g, {.6f, .5f, .45f});
    Tube(g, h.At(-hl * .4, hh, hw * .5), h.At(-hl * .4, hh + 1.1, hw * .5), .11, .10, 10);
    Lathe(g, h.On(hl * .3, hh, -hw * .4), {{.16, 0}, {.16, .3}, {.02, .34}}, 10); // the lamp's stump
  }
  { // mast, boom, wires
    const double mx = (aft ? 1.2 : -1.4) * k;
    double hd, dd, kd;
    Lines(mx / (kShipLong / 2 * k), k, hd, dd, kd);
    Writer w = W(p, Surface::RustMetal);
    Paint(w, {.75f, .60f, .50f});
    const V3 foot = b.At(mx, dd, 0), top = b.At(mx - .15, dd + 6.2 * k, 0);
    Tube(w, foot, top, .13 * k, .07 * k, 9);
    Tube(w, b.At(mx, dd + 1.5, 0), b.At(mx + (aft ? -3.2 : 3.4) * k, dd + 4.4 * k, r.Range(-.5, .5)), .075, .05, 7);
    Tube(w, b.At(mx - .12, dd + 5 * k, -.9), b.At(mx - .12, dd + 5 * k, .9), .04, .04, 6);
    Writer i = W(p, Surface::CarTrim);
    Paint(i, {.12f, .12f, .12f});
    for (double z : {-1.0, 1.0}) { Tube(i, top, b.At(mx - 1.6, dd + .4, z * hd * .95), .014, .014, 4); Tube(i, top, b.At(mx + 1.8, dd + .4, z * hd * .9), .014, .014, 4); }
    Tube(i, top, b.At(kShipLong / 2 * k * .93, dd + 1.1, 0), .016, .016, 4);
    // winch
    Writer m = W(p, Surface::RustMetal);
    Paint(m, {.62f, .50f, .44f});
    const Base q = b.On(mx + (aft ? -1.1 : 1.1), dd, 0);
    for (double z : {-.75, .7}) Bar(m, q, -.3, 0, z, .3, .75, z + .06, true);
    Tube(m, q.At(0, .45, -.7), q.At(0, .45, .72), .2, .2, 12);
  }
  { // the hold's hatch, and things on deck
    double hd, dd, kd;
    const double x = (aft ? 3.4 : -4.4) * k;
    Lines(x / (kShipLong / 2 * k), k, hd, dd, kd);
    Writer w = W(p, Surface::Timber);
    Paint(w, {.45f, .40f, .33f});
    Bar(w, b.On(x, dd, 0), -.9, 0, -.8, .9, .42, .8);
    Paint(w, {.33f, .31f, .27f});
    for (int i = 0; i < 4; ++i) Bar(w, b.On(x, dd, 0), -.96 + i * .48, .42, -.85, -.52 + i * .48, .47, .85);
    Writer g = W(p, Surface::RustMetal);
    Paint(g, {.60f, .48f, .42f});
    for (double z : {-1.0, 1.0}) Tube(g, b.At(-kShipLong / 2 * k * .86, dd, z * hd * .8), b.At(-kShipLong / 2 * k * .86, dd + 2.6, z * hd * .5), .07, .07, 7); // the gallows
    Tube(g, b.At(-kShipLong / 2 * k * .86, dd + 2.6, -hd * .5), b.At(-kShipLong / 2 * k * .86, dd + 2.6, hd * .5), .07, .07, 7);
  }
  // screw and rudder
  Writer g = W(p, Surface::RustMetal);
  Paint(g, {.45f, .38f, .33f});
  Bar(g, b.On(-kShipLong / 2 * k * .98, .15 * k, 0), -.35, 0, -.035, .25, 1.35 * k, .035, true, 0);
  for (int i = 0; i < 4; ++i) { const double a = i * kPi / 2 + .4; Bar(g, b.On(-kShipLong / 2 * k * .87, .55 * k, 0).Turned(kPi / 2).Roll(a), -.1, .05, -.02, .1, .46, .02, true, 0); }
  // tyres over the side
  Writer t = W(p, Surface::CarTrim);
  Paint(t, {.05f, .05f, .05f});
  for (int side = -1; side <= 1; side += 2)
    for (int i = 0; i < 4; ++i) {
      if (r.Chance(.35)) continue;
      const double u = -.6 + i * .33 + r.Range(-.05, .05);
      V3 q = HullAt(u, .72, k);
      const Base o = b.On(q.x, q.y, (q.z + .10) * side).Tip(kPi / 2);
      Lathe(t, o, {{.18, -.09}, {.31, -.10}, {.35, -.03}, {.35, .03}, {.31, .10}, {.18, .09}, {.18, -.09}}, 14);
    }
}

// ---------------------------------------------------------------------------------------------------- barges, bridges

void Barge_(Piece& p, const Crossing& c) {
  const double l = c.hull / 2, w2 = kBargeHalf, h = kHullHigh;
  Rng r(Hash(c.look, 5, 934));
  static const Tint paints[] = {{.30f, .20f, .15f}, {.20f, .25f, .25f}, {.33f, .28f, .17f}, {.17f, .20f, .24f}};
  const Tint t = paints[r.Int(4)];
  Base b;
  b.off = r.Range(0, 9);
  Writer w = W(p, Surface::RustMetal);
  const auto tone = [&](V3 q) { Paint(w, q.y < .45 ? Between(t, {.20f, .21f, .14f}, .7) : Between(t, {.55f, .36f, .26f}, Hash01(std::floor(q.x * 1.3), std::floor(q.z * 1.3) + q.y, 935))); w.r *= 1.5f; w.g *= 1.5f; w.bl *= 1.5f; };
  // sides and raking ends in one belt
  const double cut = .75;
  for (int side = -1; side <= 1; side += 2) {
    std::vector<V3> at;
    const int n = 7;
    for (int j = 0; j < 4; ++j) for (int i = 0; i < n; ++i) { const double y = h * j / 3, in = cut * (1 - j / 3.0), x = (-1 + 2.0 * i / (n - 1)) * (l - in); at.push_back({side > 0 ? x : -x, y, side * w2}); }
    Skin(w, at, n, 4, tone);
    std::vector<V3> end;
    for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i) { const double y = h * j / 3, in = cut * (1 - j / 3.0), z = (-1 + 2.0 * i / 3) * w2; end.push_back({side * (l - in), y, side > 0 ? z : -z}); }
    std::vector<V3> right;
    for (int j = 0; j < 4; ++j) for (int i = 3; i >= 0; --i) right.push_back(end[static_cast<size_t>(j * 4 + i)]);
    Skin(w, right, 4, 4, tone);
  }
  // deck: plates, worn along the middle
  Writer d = W(p, Surface::Metal);
  const int n = std::max(3, static_cast<int>(c.hull / 1.3));
  for (int i = 0; i < n; ++i)
    for (int j = 0; j < 3; ++j) {
      const double x0 = -l + c.hull * i / n, x1 = -l + c.hull * (i + 1) / n, z0 = -w2 + 2 * w2 * j / 3, z1 = -w2 + 2 * w2 * (j + 1) / 3;
      Paint(d, Between({.30f, .27f, .24f}, {.42f, .33f, .27f}, r()));
      d.Quad({x0, h, z0}, {x1, h, z0}, {x1, h, z1}, {x0, h, z1}, {0, 1, 0});
    }
  // edges, bitts, tyres
  Writer e = W(p, Surface::RustMetal);
  Paint(e, {.62f, .50f, .42f});
  for (double z : {-w2, w2 - .1}) Bar(e, b, -l, h, z, l, h + .07, z + .1, false, 0);
  for (double x : {-l + .5, l - .5}) for (double z : {-w2 + .35, w2 - .35}) { Lathe(e, b.On(x, h, z), {{.09, 0}, {.09, .32}, {.13, .34}, {.13, .40}, {.02, .42}}, 10); }
  Writer y = W(p, Surface::CarTrim);
  Paint(y, {.05f, .05f, .05f});
  for (double z : {-w2 - .08, w2 + .08}) for (double x : {-l * .55, 0.0, l * .55}) if (r.Chance(.7)) Lathe(y, b.On(x + r.Range(-.2, .2), h * .62, z).Tip(kPi / 2), {{.18, -.09}, {.31, -.10}, {.35, -.03}, {.35, .03}, {.31, .10}, {.18, .09}, {.18, -.09}}, 12);
  if (r.Chance(.5)) { // a heap of something under a sheet, to one side
    Writer s = W(p, Surface::Cloth);
    Paint(s, {.20f, .24f, .22f});
    { const double u = r.Range(-.4, .4) * l, v = (r.Chance(.5) ? 1 : -1) * (w2 - .5), high = r.Range(.3, .55); Soft(s, b.On(u, h, v), -.7, 0, -.32, .7, high, .32, .1); }
  }
}
/** A way of boards along x, on posts. */
void Boards(Piece& p, const Base& b, double x0, double x1, double half, double bed, Rng& r, bool rail, const std::vector<double>& posts) {
  Writer w = W(p, Surface::Timber);
  const double top = kDeck;
  for (double x = x0; x < x1 - .05; x += .195) {
    Paint(w, Between({.30f, .28f, .25f}, {.50f, .46f, .40f}, r()));
    if (r.Chance(.035)) continue; // one is missing
    const double o = r.Range(-.03, .03);
    const double askew = r.Range(-.012, .012), up = top + r.Range(-.006, .006);
    Bar(w, b.On(x, 0, o).Turned(askew), 0, top - .04, -half, .172, up, half, false, 4);
  }
  Paint(w, {.27f, .25f, .22f});
  for (double z : {-half + .12, half - .20}) Bar(w, b, x0, top - .20, z, x1, top - .042, z + .08, false, 0);
  Paint(w, {.24f, .23f, .19f});
  for (double x : posts)
    for (double z : {-half + .02, half - .02}) {
      const bool high = rail && z > 0;
      Tube(w, b.At(x + r.Range(-.05, .05), bed - .4, z * 1.12), b.At(x, high ? top + .98 : top + .10, z), .085, .07, 7);
      Paint(w, kWeed);
      Tube(w, b.At(x, bed, z * 1.10), b.At(x, -.55, z * 1.03), .098, .088, 7);
      Paint(w, {.24f, .23f, .19f});
    }
  if (rail && posts.size() > 1) {
    Paint(w, {.42f, .39f, .33f});
    for (double y : {.52, .95}) Bar(w, b, posts.front() - .1, top + y - .04, half - .06, posts.back() + .1, top + y + .04, half - .015, false, 0);
  }
}
void Way_(Piece& p, const Level& l, const Crossing& c) {
  const Base b = Standing(c.at.x, c.at.z, c.turn, Hash01(c.at.x, c.at.z, 936) * 7);
  Rng r(Hash(c.look, 7, 937));
  const double h = c.span / 2 + .7;
  const double bed = std::min(-2.4, l.High(c.at.x, c.at.z));
  if (c.how == Over::Bridge) {
    std::vector<double> posts{-c.span / 2, -c.span / 6, c.span / 6, c.span / 2};
    Boards(p, b, -h, h, kBridgeHalf, bed, r, r.Chance(.75), posts);
  } else if (c.how == Over::Barge) {
    for (int s : {-1, 1}) {
      const double in = c.hull / 2 + .06;
      Boards(p, b, s > 0 ? in : -h, s > 0 ? h : -in, kStageHalf, bed, r, false, {s * (in + .2), s * (c.span / 2 + .1)});
      Writer t = W(p, Surface::CarTrim); // and what it rubs against
      Paint(t, {.05f, .05f, .05f});
      Lathe(t, b.On(s * (in - .02), -.35, 0).Turned(kPi / 2).Tip(kPi / 2), {{.16, -.07}, {.28, -.08}, {.32, 0}, {.28, .08}, {.16, .07}, {.16, -.07}}, 12);
    }
  } else {
    const P2 e = plan::Unit(To(c.a, c.b)), s = plan::Left(e);
    Writer w = W(p, Surface::Rock);
    for (int k = static_cast<int>(c.span * 9); k > 0; --k) {
      const double u = r.Range(-c.span / 2 - .4, c.span / 2 + .4), v = r.Range(-3.0, 3.0), big = std::fabs(v) < .8 ? r.Range(.12, .22) : r.Range(.25, .6);
      const P2 q = c.at + e * u + s * v;
      const double y = l.Fine(q.x, q.z);
      Tint t = Between({.50f, .48f, .45f}, {.86f, .83f, .76f}, r());
      if (y < -.6) t = Between(t, kWeed, .6);
      const double lies = r.Range(-3, 3), tips = r.Range(-.3, .3), tall = big * r.Range(.5, .8), wide = big * r.Range(.7, 1);
      Stone(w, Standing(q.x, q.z, lies).On(0, y + (std::fabs(v) < .8 ? -.04 : big * .2), 0).Tip(tips), big, tall, wide, static_cast<uint32_t>(r.Int(1 << 20)), t);
    }
  }
}

// ---------------------------------------------------------------------------------------------------- the breakwater

P2 WallAt(double z, double across) { const double t = Level::WallTurn(z); return P2{Level::WallX(z), z} + P2{std::sin(t), -std::cos(t)} * across; } // across: to the east
void Wall_(Piece& p, const Level& l, double z0, double z1) {
  Rng r(Hash(l.seed, static_cast<uint32_t>(z0 * 4), 938));
  const auto at = [&](double z, double a, double y) { const P2 q = WallAt(z, a); return V3{q.x, y, q.z}; };
  constexpr double top = kWallTop, h = kWallHalf;
  const Tint stone = Between({.46f, .45f, .42f}, {.58f, .56f, .52f}, r());
  Writer f = W(p, Surface::ConcreteFloor), w = W(p, Surface::ConcreteWall);
  f.a = .5f;
  // the top: a slab with a joint at its end
  const double j = .012;
  for (int k = 0; k < 4; ++k) {
    const double a0 = -h + h * k / 2, a1 = a0 + h / 2;
    Paint(f, Between(stone, {.44f, .43f, .39f}, r() * .5));
    f.Quad(at(z0 + j, a0, top), at(z0 + j, a1, top), at(z1 - j, a1, top), at(z1 - j, a0, top), {0, 1, 0});
  }
  Paint(f, {.14f, .14f, .13f});
  f.Quad(at(z1 - j, -h, top - .01), at(z1 - j, h, top - .01), at(z1 + j, h, top - .01), at(z1 + j, -h, top - .01), {0, 1, 0});
  // its sides: coping, two courses, and what the water leaves
  static const double rows[] = {-.5, .15, .5, .85, 1.25, kWallTop - .26, kWallTop - .26, kWallTop};
  static const double out[] = {.06, .05, .045, .04, .02, .0, .07, .07};
  for (int side = -1; side <= 1; side += 2) {
    const P2 n2 = WallAt((z0 + z1) / 2, side) - WallAt((z0 + z1) / 2, 0);
    const V3 n{n2.x, 0, n2.z};
    for (int k = 0; k < 7; ++k) {
      const V3 q[4] = {at(z0, side * (h + out[k]), rows[k]), at(z1, side * (h + out[k]), rows[k]), at(z1, side * (h + out[k + 1]), rows[k + 1]), at(z0, side * (h + out[k + 1]), rows[k + 1])};
      const V3 m = k == 5 ? V3{0, -1, 0} : n;
      const auto tint = [&](double y) { return y < .3 ? kWeed : y < .95 ? Between(kWeed, stone, (y - .3) / .65 * .7) : y < 1.35 ? Between(stone, {.40f, .40f, .34f}, .5) : stone; };
      for (int c = 0; c < 4; ++c) { Paint(w, tint(q[c].y)); const double u = (c == 0 || c == 3) ? z0 : z1; w.Push(q[c], m, u, -q[c].y); }
      w.Close(q[0], q[1], q[2], m);
    }
    // stones at its foot
    Writer s = W(p, Surface::Rock);
    for (int k = 0; k < 4; ++k) {
      if (r.Chance(.3)) continue;
      const double z = r.Range(z0, z1), a = side * (h + r.Range(.15, .7)), big = r.Range(.14, .34);
      const P2 q = WallAt(z, a);
      const double lies = r.Range(-3, 3), bare = r();
      Stone(s, Standing(q.x, q.z, lies).On(0, l.Fine(q.x, q.z) + big * .1, 0), big, big * .6, big * .8, static_cast<uint32_t>(r.Int(1 << 20)), Between(kWeed, {.72f, .70f, .63f}, bare));
    }
  }
}
void WallThings(Piece& p, const Level& l, int chunk) {
  Rng r(Hash(l.seed, 1, 939));
  const auto clear = [&](double z, int side) { for (const Steps& s : l.steps) if (std::fabs(Round(s.top.z - z)) < 5 && s.side == side) return false; return std::fabs(Round(z - l.startZ)) > 3; };
  for (int k = 0; k < 33; ++k) { // bollards
    const double z = (k + r.Range(.2, .8)) * kSize / 33;
    const int side = r.Chance(.5) ? 1 : -1;
    const P2 q = WallAt(z, side * (kWallHalf - .35));
    if (!Mine(chunk, q) || !clear(z, side)) continue;
    Writer w = W(p, Surface::RustMetal);
    Paint(w, {.42f, .36f, .33f});
    Lathe(w, Standing(q.x, q.z, 0).On(0, kWallTop, 0), {{.20, 0}, {.20, .04}, {.12, .08}, {.11, .30}, {.17, .36}, {.17, .42}, {.10, .47}, {0, .48}}, 14);
  }
  for (int k = 0; k < 20; ++k) { // lamps that nobody lights
    const double z = (k + .5) * kSize / 20 + r.Range(-2, 2);
    const P2 q = WallAt(z, -kWallHalf + .3);
    const double lean = r.Range(-.03, .03), turn = Level::WallTurn(z) - kPi / 2;
    if (!Mine(chunk, q) || !clear(z, -1)) continue;
    const Base b = Standing(q.x, q.z, turn).On(0, kWallTop, 0).Roll(lean);
    Writer w = W(p, Surface::Metal);
    Paint(w, {.20f, .25f, .24f});
    Lathe(w, b, {{.15, 0}, {.15, .10}, {.085, .16}, {.06, 1.0}, {.045, 3.3}, {.045, 3.5}}, 10);
    Tube(w, b.At(0, 3.5, 0), b.At(.55, 3.85, 0), .035, .03, 7);
    Lathe(w, b.On(.62, 3.70, 0), {{.20, 0}, {.17, .07}, {.05, .17}, {0, .20}}, 14);
    Writer g = W(p, Surface::Gloss);
    Paint(g, {.52f, .54f, .50f});
    Lathe(g, b.On(.62, 3.57, 0), {{0, 0}, {.10, .03}, {.12, .09}, {.12, .13}}, 12);
  }
  for (int k = 0; k < 60; ++k) { // rings and rust below them
    const double z = (k + r.Range(.1, .9)) * kSize / 60;
    const int side = r.Chance(.5) ? 1 : -1;
    const P2 q = WallAt(z, side * (kWallHalf + .035));
    if (!Mine(chunk, q) || !clear(z, side)) continue;
    const P2 n = WallAt(z, side) - WallAt(z, 0);
    const Base b = Hanging(q, 1.30, n);
    Writer w = W(p, Surface::RustMetal);
    Paint(w, {.45f, .34f, .28f});
    Bar(w, b, -.05, .08, 0, .05, .18, .06, false, 0);
    for (int i = 0; i < 10; ++i) { const double a = i * kPi / 5, c = a + kPi / 5; Tube(w, b.At(std::sin(a) * .11, std::cos(a) * .11, .06), b.At(std::sin(c) * .11, std::cos(c) * .11, .06), .014, .014, 5); }
    Mark(p, kStainRustRun, b.At(0, -.38, .012), b.Dir(.12, 0, 0), b.Dir(0, -.42, 0), {n.x, 0, n.z}, .7);
  }
}
void Steps_(Piece& p, const Steps& s) {
  const Base b = Standing(s.top.x, s.top.z, Level::WallTurn(s.top.z) + (s.way > 0 ? 0 : kPi));
  Writer w = W(p, Surface::ConcreteWall), f = W(p, Surface::ConcreteFloor);
  f.a = .6f;
  const double h = kStepsWide / 2;
  const auto put = [&](double u0, double u1, double top) {
    const Tint t = top < .45 ? kWeed : top < .95 ? Tint{.30f, .31f, .25f} : Tint{.50f, .49f, .45f};
    Paint(w, t);
    Bar(w, b, u0, -.5, -h, u1, top, h, false, 4 | 8);
    Paint(f, t, 1.05);
    f.Quad(b.At(u0, top, -h), b.At(u1, top, -h), b.At(u1, top, h), b.At(u0, top, h), {0, 1, 0});
  };
  put(-.5, .5, kWallTop);
  for (int k = 1; k < kWallSteps; ++k) put(.5 + (k - 1) * kStepLong, .5 + k * kStepLong, kWallTop * (1 - static_cast<double>(k) / kWallSteps));
  // a rail on the open side
  const double z = (s.side * s.way > 0 ? -1 : 1) * (h - .06); // Left of +u is towards the wall for one of the two
  const double far = kWallSteps * kStepLong - .1;
  Writer m = W(p, Surface::RustMetal);
  Paint(m, {.50f, .40f, .34f});
  const auto high = [&](double u) { return u < .5 ? kWallTop : kWallTop * (1 - (u - .5) / (kWallSteps * kStepLong)); };
  for (double u : {-.4, .55, 2.0, far}) Tube(m, b.At(u, high(u) - .1, z), b.At(u, high(u) + .92, z), .022, .022, 7);
  Tube(m, b.At(-.4, kWallTop + .92, z), b.At(.55, high(.55) + .92, z), .026, .026, 7);
  Tube(m, b.At(.55, high(.55) + .92, z), b.At(far, high(far) + .92, z), .026, .026, 7);
  Ball(m, b.At(-.4, kWallTop + .92, z), .026, 8, 4);
  Ball(m, b.At(far, high(far) + .92, z), .026, 8, 4);
  Ball(m, b.At(.55, high(.55) + .92, z), .026, 8, 4);
}
void Hut(Piece& p, const Level& l) {
  const P2 q = WallAt(l.startZ, -1.05);
  const double t = Level::WallTurn(l.startZ);
  const Base b = Standing(q.x, q.z, t).On(0, kWallTop, 0); // x along the wall, z to the west
  Writer w = W(p, Surface::ConcreteWall);
  Paint(w, {.62f, .61f, .56f});
  Bar(w, b, -1.3, 0, -1.15, 1.3, 2.5, 1.15);
  Paint(w, {.44f, .43f, .40f});
  Bar(w, b, -1.45, 2.5, -1.3, 1.45, 2.66, 1.3, false, 0);
  Bar(w, b, -1.34, 0, -1.19, 1.34, .22, 1.19);
  Writer m = W(p, Surface::Metal);
  Paint(m, {.22f, .30f, .27f});
  const Base d = b.On(0, 0, -1.15); // the door one came by, on the side of the walk
  Bar(m, d, -.45, .02, -.05, .45, 2.05, 0, true);
  Paint(m, {.14f, .18f, .17f});
  Bar(m, d, -.53, 0, -.07, -.45, 2.13, 0, true);
  Bar(m, d, .45, 0, -.07, .53, 2.13, 0, true);
  Bar(m, d, -.53, 2.05, -.07, .53, 2.13, 0, false, 0);
  Paint(m, {.5f, .5f, .46f});
  Tube(m, d.At(.33, 1.0, -.09), d.At(.33, 1.16, -.09), .014, .014, 6);
  // the light on its roof
  Writer g = W(p, Surface::Metal);
  Paint(g, {.42f, .13f, .09f});
  Lathe(g, b.On(.5, 2.66, .3), {{.36, 0}, {.36, .5}, {.30, .52}}, 16);
  Lathe(g, b.On(.5, 3.7, .3), {{.42, 0}, {.42, .05}, {.20, .26}, {.05, .34}, {.03, .6}, {0, .6}}, 16);
  Writer v = W(p, Surface::Gloss);
  Paint(v, {.42f, .48f, .46f});
  Lathe(v, b.On(.5, 3.16, .3), {{.27, 0}, {.27, .56}}, 16);
  Paint(g, {.35f, .12f, .09f});
  for (int k = 0; k < 6; ++k) { const double a = k * kPi / 3; Tube(g, b.At(.5 + .29 * std::cos(a), 3.16, .3 + .29 * std::sin(a)), b.At(.5 + .29 * std::cos(a), 3.72, .3 + .29 * std::sin(a)), .018, .018, 5); }
  for (int k = 0; k < 4; ++k) Mark(p, k % 2 ? kStainRun : kStainRustRun, b.At(-1.0 + k * .62, 2.05, -1.157), b.Dir(.2, 0, 0), b.Dir(0, -.45, 0), b.Dir(0, 0, -1), .55);
}

// ---------------------------------------------------------------------------------------------------- what was left

/** The mud of a place: its colour, and how wet it is. */
struct Silt { Tint t; float wet = 0; };
/** `h`, `slope`: how high the place lies, and how steep; `run`: 1 where water runs down a bank. */
Silt SiltAt(const Level& l, P2 q, double h, double slope, double run) {
  const double deep = Ease((-.35 - h) / 1.5), bank = Ease((slope - .5) / 1.2), a = Noise(q, 61, l.seed + 21), c = Noise(q, 23, l.seed + 22), e = Noise(q, 210, l.seed + 23);
  Tint t = Between({.60f, .54f, .45f}, {.46f, .41f, .34f}, a * .8 + e * .3);
  t = Between(t, {.42f, .43f, .29f}, Ease((c - .62) / .2) * .55 * (1 - deep)); // green where nobody walks
  // a bank: brown where the air gets at it, grey below, in the layers it was laid down in
  const double layer = Lumps({7.3, h * 5.5 + .5 * Lumps({q.x * .35, 0, q.z * .35}, l.seed + 35), 1.7}, l.seed + 34);
  t = Between(t, Between({.455f, .41f, .345f}, {.36f, .352f, .328f}, Ease((-.25 - h) / .7) * .8 + .22 * layer), bank * .9);
  t = Between(t, {.33f, .32f, .29f}, deep * .85 * (1 - .6 * bank));
  t = Between(t, {.24f, .235f, .215f}, run * bank * .55);
  double wet = .22 + .75 * Ease((Noise(q, 40, l.seed + 24) - .50) / .28) + .2 * (e - .5); // pools
  wet = std::max(wet * (1 - bank), std::max(deep * (1 - .8 * bank) * (.62 + .4 * Noise(q, 75, l.seed + 25)), bank * (.46 + .50 * run)));
  return {t, static_cast<float>(std::max(0.0, std::min(1.0, wet)))};
}
/**
 * Mud the sea has laid against something that sank in, round an outline of 2x by 2z in its frame: deep on the side it came from, shallow behind it, and
 * running out into the ground. `round`: the radius of its corners, and about how far it goes in under the thing.
 */
void Heap(Piece& p, const Level& l, const Base& b, double x, double z, double high, uint32_t look, double round = .40) {
  static const double kOut[] = {-1, 0, .08, .20, .36, .56, .78, 1}; // from under the thing to where the heap ends
  constexpr int kRows = 8;
  Rng r(Hash(look, 23, 944));
  const double from = r.Range(-kPi, kPi), u = 2 * (x - round), v = 2 * (z - round), bend = kPi / 2 * round, all = 2 * (u + v) + 4 * bend;
  const uint32_t seed = Hash(look, 24, 944);
  const int n = std::max(16, static_cast<int>(all / .16));
  std::vector<V3> at;
  std::vector<float> ground;
  for (int j = 0; j < kRows; ++j)
    for (int i = 0; i < n; ++i) {
      double s = all * i / n;
      P2 q, way;
      for (int k = 0; k < 4; ++k) { // a side, then the corner after it
        const double len = k % 2 ? u : v, off = k % 2 ? z : x, turn = k * kPi / 2;
        const P2 to{std::cos(turn), std::sin(turn)}, along{-to.z, to.x};
        if (s <= len) { way = to; q = to * off + along * (s - len / 2); break; }
        s -= len;
        if (s <= bend || k == 3) { const double c = turn + s / round; way = {std::cos(c), std::sin(c)}; q = to * (off - round) + along * (len / 2) + way * round; break; }
        s -= bend;
      }
      const double lee = .5 + .5 * std::cos(std::atan2(way.z, way.x) - from), f = kOut[j];
      const double top = high * (.30 + .70 * lee) * (1 + .34 * Lumps({q.x * .9, 2.5, q.z * .9}, seed)), wide = (.28 + .80 * lee) * (1 + .36 * Lumps({q.x * .7, 7.5, q.z * .7}, seed));
      const P2 e = q + way * (f < 0 ? -.9 * round : f * wide);
      V3 g = b.At(e.x, 0, e.z);
      const double low = l.Fine(g.x, g.z), up = f < 0 ? top : top * std::pow(1 - f, 1.8) - .035 * f * f;
      g.y = low + up + .035 * std::min(1.0, up / .06) * Lumps({g.x * 4.1, 1.5, g.z * 4.1}, seed) * (up > 0 ? 1 : 0);
      at.push_back(g);
      ground.push_back(static_cast<float>(low));
    }
  const auto P = [&](int i, int j) { return at[static_cast<size_t>(std::max(0, std::min(kRows - 1, j))) * static_cast<size_t>(n) + static_cast<size_t>((i + n) % n)]; };
  Writer w = W(p, Surface::Mud);
  const uint32_t first = static_cast<uint32_t>(w.b.Verts());
  for (int j = 0; j < kRows; ++j)
    for (int i = 0; i < n; ++i) {
      const V3 q = P(i, j);
      const P2 g = l.Rise(q.x, q.z);
      const double f = std::max(0.0, kOut[j]), dark = .52 + .48 * Ease(f * 1.5); // it stands in the dark of what it lies against
      const V3 own = Unit1(Cross(Sub(P(i + 1, j), P(i - 1, j)), Sub(P(i, j + 1), P(i, j - 1)))), flat = Unit1(V3{-g.x, 1, -g.z}), m = Unit1(Add(Times(own, 1 - Ease((f - .3) / .6)), flat, Ease((f - .3) / .6))); // no edge where it ends
      const Silt s = SiltAt(l, {q.x, q.z}, static_cast<double>(ground[static_cast<size_t>(j * n + i)]), 0, 0);
      const float k = static_cast<float>(dark);
      Paint(w, {s.t.r * k, s.t.g * k, s.t.b * k});
      w.a = static_cast<float>(static_cast<double>(s.wet) * (.55 + .45 * f));
      w.Push(q, m, q.x, q.z);
    }
  for (int j = 0; j + 1 < kRows; ++j)
    for (int i = 0; i < n; ++i) {
      const uint32_t row = first + static_cast<uint32_t>(j * n), a = row + static_cast<uint32_t>(i), c = row + static_cast<uint32_t>((i + 1) % n), d = a + static_cast<uint32_t>(n), e = c + static_cast<uint32_t>(n);
      w.b.idx.insert(w.b.idx.end(), {a, c, e, a, e, d});
    }
}

void Thing_(Piece& p, const Level& l, const Thing& t) {
  Rng r(Hash(t.look, 11, 940));
  const double k = t.size;
  const Base b = Standing(t.at.x, t.at.z, t.turn, Hash01(t.at.x, t.at.z, 941) * 9).On(0, t.y, 0);
  const auto rust = [&](double v) { return Between({.36f, .27f, .22f}, {.62f, .46f, .38f}, v); };
  switch (t.kind) {
    case Roof: { // only its upper part looks out
      Heap(p, l, b, 3.25 * k, 2.80 * k, .36, t.look, .9);
      const Base h = b.On(0, .12, 0).Tip(t.lean).Roll(t.lean * .6);
      const double x = 3.3 * k, z = 2.6 * k, y = 2.1 * k;
      Writer w = W(p, Surface::Shingle);
      for (int s = -1; s <= 1; s += 2)
        for (int i = 0; i < 6; ++i) {
          const double x0 = -x + i * x / 3, x1 = x0 + x / 3;
          Paint(w, Between({.30f, .19f, .15f}, {.42f, .30f, .24f}, r()));
          const V3 q[4] = {h.At(x0, -.5, s * z * 1.24), h.At(x1, -.5, s * z * 1.24), h.At(x1, y, 0), h.At(x0, y, 0)};
          const V3 n = h.Dir(0, z * 1.24, s * (y + .5));
          const double nl = Length(n), run = std::hypot(z * 1.24, y + .5);
          Face(w, q, {n.x / nl, n.y / nl, n.z / nl}, {x0, run, x1, run, x1, 0, x0, 0}, {.6f, .6f, 1, 1});
        }
      Writer g = W(p, Surface::Plaster);
      Paint(g, {.52f, .50f, .43f});
      for (int s = -1; s <= 1; s += 2) {
        const V3 q[4] = {h.At(s * x * .95, -.5, -z * 1.2), h.At(s * x * .95, -.5, z * 1.2), h.At(s * x * .95, y - .04, .01), h.At(s * x * .95, y - .04, -.01)};
        Face(g, q, h.Dir(s, 0, 0), {-z, .5, z, .5, 0, -y, 0, -y}, {.6f, .6f, 1, 1});
      }
      Writer c = W(p, Surface::BrickWall), m = W(p, Surface::ConcreteWall), v = W(p, Surface::Gloss);
      Paint(c, {.60f, .50f, .44f});
      Bar(c, h, x * .35, y * .4, -.62, x * .35 + .75, y + .75, .0, false, 4 | 8);
      Paint(m, {.40f, .39f, .35f});
      Bar(m, h, x * .35 - .06, y + .75, -.68, x * .35 + .81, y + .85, .06, false, 0);
      Paint(v, {.32f, .21f, .15f});
      for (int i = 0; i < 2; ++i) if (i || t.look % 3) Lathe(v, h.On(x * .35 + .20 + .35 * i, y + .85, -.31), {{.11, 0}, {.09, .26}, {.11, .28}, {.11, .33}, {.08, .33}, {.075, .10}}, 12); // one of its pots may be gone
      Writer t2 = W(p, Surface::Timber);
      Paint(t2, {.42f, .38f, .32f});
      Bar(t2, h, -x - .045, y - .03, -.09, x + .045, y + .05, .09, false, 0);
      const double run = std::hypot(z * 1.24, y + .5), tip = std::asin((y + .5) / run);
      for (int s = -1; s <= 1; s += 2) {
        for (int d = -1; d <= 1; d += 2) { // a board up each edge of the roof, and what is behind it
          const Base e = h.On(0, y, 0).Tip(d * tip);
          const double z0 = d > 0 ? .04 : -run, z1 = d > 0 ? run : -.04, x0 = s > 0 ? x : -x - .032;
          Paint(t2, Between({.36f, .33f, .27f}, {.50f, .46f, .39f}, r()));
          Bar(t2, e, x0, -.17, z0, x0 + .032, .022, z1, false, 0);
          Bar(t2, e, s > 0 ? x * .95 : -x, -.034, z0, s > 0 ? x : -x * .95, -.016, z1, false, 63 & ~4);
        }
        // the attic's window, blind with silt
        const Base e = h.On(s * x * .95, .56 * y, 0).Turned(-s * kPi / 2);
        Paint(t2, {.46f, .43f, .36f});
        for (double q : {-.33, .27}) Bar(t2, e, q, -.36, -.02, q + .06, .36, .045, true, 0);
        for (double q : {-.42, -.03, .36}) Bar(t2, e, q < -.4 ? -.37 : -.27, q, -.02, q < -.4 ? .37 : .27, q + .06, q < -.4 ? .075 : .04, false, 0);
        Paint(v, {.085f, .080f, .062f});
        for (double q : {-.36, .03}) Bar(v, e, -.27, q, .008, .27, q + .33, .014, false, 63 & ~32);
      }
      break;
    }
    case Pole: {
      const Base q = b.Roll(t.lean).Tip(t.lean * .7);
      Writer w = W(p, Surface::Timber);
      Paint(w, {.29f, .26f, .22f});
      Tube(w, q.At(0, -1, 0), q.At(0, 7.6, 0), .15, .10, 9);
      Paint(w, kWeed);
      Tube(w, q.At(0, -1, 0), q.At(0, .7, 0), .165, .155, 9);
      Paint(w, {.33f, .30f, .26f});
      Bar(w, q, -.05, 6.9, -.95, .05, 7.02, .95, false, 0);
      if (t.look % 3 == 0) Bar(w, q, -.05, 6.3, -.7, .05, 6.41, .7, false, 0);
      Writer g = W(p, Surface::Gloss);
      Paint(g, {.42f, .50f, .46f});
      for (double z : {-.85, -.45, .45, .85}) Lathe(g, q.On(0, 7.02, z), {{.025, 0}, {.05, .03}, {.05, .10}, {.02, .13}}, 8);
      // the wire to the next one, if that stands
      for (const Thing& o : l.things) {
        if (o.kind != Pole || o.look != t.look + 1) continue;
        const Base n = Standing(o.at.x, o.at.z, o.turn).On(0, o.y, 0).Roll(o.lean).Tip(o.lean * .7);
        const P2 d = To(t.at, o.at);
        Writer i = W(p, Surface::CarTrim);
        Paint(i, {.10f, .10f, .10f});
        for (double z : {-.85, .85}) {
          const V3 a = q.At(0, 7.12, z);
          V3 e = n.At(0, 7.12, z);
          e.x += t.at.x + d.x - o.at.x;
          e.z += t.at.z + d.z - o.at.z;
          if (z > 0 && t.look % 4 == 1) { Tube(i, a, b.At(1.4, .05, 1.8), .011, .011, 4); continue; } // it hangs down
          V3 was = a;
          for (int s = 1; s <= 9; ++s) { const double f = s / 9.0; V3 v = Add(a, Sub(e, a), f); v.y -= 1.5 * 4 * f * (1 - f); Tube(i, was, v, .011, .011, 4); was = v; }
        }
      }
      break;
    }
    case LampPost: {
      const Base q = b.Roll(t.lean * 1.6).Tip(t.lean);
      Writer w = W(p, Surface::Metal);
      Paint(w, {.17f, .20f, .19f});
      Lathe(w, q.On(0, -.3, 0), {{.13, 0}, {.13, .9}, {.08, 1.0}, {.055, 3.6}, {.05, 3.9}}, 10);
      Lathe(w, q.On(0, 3.6, 0), {{.05, 0}, {.17, .08}, {.17, .11}}, 10);
      Lathe(w, q.On(0, 4.17, 0), {{.20, 0}, {.12, .12}, {.02, .20}, {.0, .28}}, 10);
      Writer g = W(p, Surface::Gloss);
      Paint(g, {.58f, .59f, .54f});
      Lathe(g, q.On(0, 3.71, 0), {{.10, 0}, {.17, .22}, {.18, .44}, {.17, .46}}, 10);
      break;
    }
    case Stakes: { // where something was grown once
      Writer w = W(p, Surface::Timber);
      for (double z : {-1.8, 0.0, 1.8})
        for (int i = 0; i < 8; ++i) {
          const double x = (-3.4 + i * .97) * k, h = r.Range(.45, 1.05);
          if (r.Chance(.12)) continue;
          Paint(w, Between(kWeed, {.33f, .30f, .26f}, r()));
          const double x0 = x + r.Range(-.05, .05), x1 = x + r.Range(-.12, .12), z1 = z * k + r.Range(-.1, .1);
          Tube(w, b.At(x0, -.3, z * k), b.At(x1, h, z1), .04, .032, 6);
          if (i < 7 && r.Chance(.6)) { Paint(w, {.24f, .24f, .19f}); Bar(w, b, x, .32, z * k - .02, x + .97 * k, .36, z * k + .02, false, 0); }
        }
      Writer s = W(p, Surface::Cloth);
      Paint(s, {.10f, .10f, .08f});
      for (int i = 0; i < 4; ++i) { const double x = r.Range(-3, 2) * k, z = (r.Int(3) - 1) * 1.8 * k; Soft(s, b.On(x, .06 + .009 * i, z + .28 + .021 * i), -.45, 0, -.16, .45, .14, .16, .06); } // (two may lie on one another)
      break;
    }
    case Buoy: {
      const Base q = b.On(0, .28 * k, 0).Tip(t.lean + .35).Roll(t.lean);
      Writer w = W(p, Surface::Metal);
      const Tint c = t.look % 2 ? Tint{.46f, .11f, .07f} : Tint{.15f, .30f, .18f};
      Paint(w, c);
      Lathe(w, q, {{0, -.55 * k}, {.42 * k, -.42 * k}, {.68 * k, -.05 * k}, {.68 * k, .22 * k}, {.55 * k, .36 * k}, {.20 * k, .42 * k}}, 18);
      Paint(w, c, .8);
      for (int i = 0; i < 4; ++i) { const double a = i * kPi / 2; Tube(w, q.At(std::cos(a) * .45 * k, .36 * k, std::sin(a) * .45 * k), q.At(std::cos(a) * .12 * k, 1.75 * k, std::sin(a) * .12 * k), .028, .022, 6); }
      Lathe(w, q.On(0, 1.72 * k, 0), {{.18 * k, 0}, {.18 * k, .05}, {.07, .10}, {.07, .24}, {0, .26}}, 12);
      Writer g = W(p, Surface::RustMetal);
      Paint(g, rust(.4));
      V3 was = q.At(0, -.5 * k, 0);
      for (int i = 0; i < 9; ++i) { const P2 e{std::cos(t.turn + 1 + i * .13), std::sin(t.turn + 1 + i * .13)}; const V3 n{was.x + e.x * .26, 0, was.z + e.z * .26}; const V3 v{n.x, l.Fine(n.x, n.z) + .02, n.z}; Tube(g, was, v, .03, .03, 5); was = v; }
      break;
    }
    case Anchor: {
      const Base q = b.On(0, .1, 0).Tip(-1.15);
      Writer w = W(p, Surface::RustMetal);
      Paint(w, rust(.3));
      Tube(w, q.At(0, -.1, 0), q.At(0, 1.7 * k, 0), .065, .05, 8);
      for (int s = -1; s <= 1; s += 2) {
        V3 was = q.At(0, 0, 0);
        for (int i = 1; i <= 6; ++i) { const double a = i / 6.0 * 1.15; const V3 v = q.At(s * std::sin(a) * .85 * k, (1 - std::cos(a)) * .85 * k - .02, 0); Tube(w, was, v, .06, .05, 7); was = v; }
        Bar(w, q.On(s * .74 * k, .42 * k, 0).Roll(-s * .5), -.05, -.12, -.13, .05, .22, .13, true, 0);
      }
      Tube(w, q.At(0, 1.5 * k, -.6 * k), q.At(0, 1.5 * k, .6 * k), .045, .045, 7);
      for (int i = 0; i < 8; ++i) { const double a = i * kPi / 4, c = a + kPi / 4; Tube(w, q.At(std::sin(a) * .11, 1.8 * k + std::cos(a) * .11, 0), q.At(std::sin(c) * .11, 1.8 * k + std::cos(c) * .11, 0), .02, .02, 5); }
      break;
    }
    case SunkCar: {
      Piece c;
      Car car;
      car.kind = static_cast<CarKind>(t.look % 4);
      car.look = t.look;
      CarPiece(c, car);
      double x = 0, z = 0;
      const std::vector<float>& body = c.surf[static_cast<size_t>(Surface::CarPaint)].pos;
      for (size_t i = 0; i + 2 < body.size(); i += 3) if (body[i + 1] > .3f && body[i + 1] < .6f) { x = std::max(x, std::fabs(static_cast<double>(body[i]))); z = std::max(z, std::fabs(static_cast<double>(body[i + 2]))); }
      Drowned(c, t.look);
      Heap(p, l, b, x - .04, z - .02, .30, t.look);
      Into(p, c, b.On(0, -.42, 0).Roll(t.lean * .6 + .06).Tip(t.lean));
      break;
    }
    case Crates: for (int i = 0; i < 3; ++i) {
      const double s = (.42 + .08 * i) * k;
      const Base q = b.On((i - 1) * .55 * k, i == 1 ? .02 : -.06, (i % 2) * .2).Turned(r.Range(-.7, .7)).Tip(i == 2 ? .5 : t.lean);
      Writer w = W(p, Surface::Timber);
      for (int j = 0; j < 4; ++j) { Paint(w, Between({.33f, .30f, .26f}, {.52f, .46f, .38f}, r())); Bar(w, q, -s * .6, j * .13 * k, -s * .5, s * .6, j * .13 * k + .10 * k, s * .5); }
      Paint(w, {.27f, .25f, .21f});
      for (double x : {-.6, .6}) for (double z : {-.5, .5}) Bar(w, q, x * s - .03, 0, z * s - .03, x * s + .03, .52 * k, z * s + .03, true, 0);
    } break;
    case Pots: for (int i = 0; i < 3; ++i) { // lobster pots
      const Base q = b.On(std::cos(i * 2.1) * .42 * k, i == 2 ? .34 * k : 0, std::sin(i * 2.1) * .42 * k).Turned(i * 1.1 + t.turn);
      Writer w = W(p, Surface::Timber);
      Paint(w, {.30f, .28f, .23f});
      Bar(w, q, -.4 * k, -.05, -.24 * k, .4 * k, .02, .24 * k, false, 0);
      for (int j = 0; j < 4; ++j) { V3 was = q.At((-.38 + j * .253) * k, 0, -.23 * k); for (int a = 1; a <= 6; ++a) { const double e = a / 6.0 * kPi; const V3 v = q.At((-.38 + j * .253) * k, std::sin(e) * .36 * k, -std::cos(e) * .23 * k); Tube(w, was, v, .014, .014, 5); was = v; } }
      for (int a = 1; a <= 5; ++a) { const double e = a / 6.0 * kPi; Tube(w, q.At(-.39 * k, std::sin(e) * .36 * k, -std::cos(e) * .23 * k), q.At(.39 * k, std::sin(e) * .36 * k, -std::cos(e) * .23 * k), .010, .010, 4); }
    } break;
    case Tyre: {
      Writer w = W(p, Surface::CarTrim);
      Paint(w, {.055f, .055f, .05f});
      Lathe(w, b.On(0, .04, 0).Tip(t.lean * 2), {{.19, -.10}, {.31, -.11}, {.35, -.04}, {.35, .04}, {.31, .10}, {.19, .09}, {.19, -.10}}, 18);
      break;
    }
    case Driftwood: {
      Writer w = W(p, Surface::Timber);
      Paint(w, {.52f, .49f, .43f});
      V3 was = b.At(-1.4 * k, .02, 0);
      for (int i = 1; i <= 6; ++i) { const V3 v = b.At((-1.4 + i * .47) * k, .05 + .10 * std::sin(i * 1.3), .12 * std::sin(i * 2.1) * k); Tube(w, was, v, (.12 - i * .012) * k, (.12 - (i + 1) * .012) * k, 7); was = v; }
      Tube(w, b.At(.1 * k, .08, 0), b.At(.7 * k, .38 * k, .35 * k), .05 * k, .02 * k, 6);
      Tube(w, b.At(-.7 * k, .08, 0), b.At(-.35 * k, .30 * k, -.45 * k), .05 * k, .018 * k, 6);
      break;
    }
    case Rock: {
      Writer w = W(p, Surface::Rock);
      Stone(w, b.On(0, .12 * k, 0), .62 * k, .46 * k, .5 * k, t.look, Between({.46f, .46f, .40f}, {.76f, .74f, .67f}, r()));
      if (r.Chance(.5)) Stone(w, b.On(.7 * k, 0, .4 * k), .25 * k, .2 * k, .3 * k, t.look + 1, {.52f, .53f, .44f});
      break;
    }
    case Bench: {
      const Base q = b.On(0, -.06, 0).Roll(t.lean).Tip(t.lean * .8);
      Writer w = W(p, Surface::Timber), m = W(p, Surface::RustMetal);
      for (int i = 0; i < 4; ++i) { Paint(w, Between({.35f, .31f, .25f}, {.50f, .45f, .37f}, r())); Bar(w, q, -.8, .43, -.24 + i * .12, .8, .465, -.14 + i * .12, false, 0); }
      for (int i = 0; i < 3; ++i) { Paint(w, Between({.35f, .31f, .25f}, {.50f, .45f, .37f}, r())); Bar(w, q, -.8, .56 + i * .13, .25 + i * .02, .8, .66 + i * .13, .28 + i * .02, false, 0); }
      Paint(m, rust(.2));
      for (double x : {-.62, .62}) { Tube(m, q.At(x, 0, -.2), q.At(x, .43, -.2), .025, .025, 6); Tube(m, q.At(x, 0, .22), q.At(x, .95, .31), .025, .02, 6); Bar(m, q, x - .02, .40, -.24, x + .02, .43, .24, false, 0); }
      break;
    }
    case Chair: {
      const Base q = b.On(0, -.08, 0).Roll(t.lean).Tip(-t.lean * .7);
      Writer w = W(p, Surface::Wood);
      Paint(w, t.look % 2 ? Tint{.40f, .28f, .18f} : Tint{.52f, .50f, .44f});
      for (double x : {-.19, .19}) { Tube(w, q.At(x, -.1, -.19), q.At(x, .45, -.19), .02, .02, 6); Tube(w, q.At(x, -.1, .19), q.At(x, .92, .23), .02, .018, 6); }
      Bar(w, q, -.22, .44, -.22, .22, .475, .22, false, 0);
      for (double y : {.62, .76, .88}) Bar(w, q, -.19, y - .03, .20, .19, y + .03, .225, false, 0);
      break;
    }
    default: break;
  }
}

/** The stairs in the mud, the passage below them, and what shows them from afar. */
void Down_(Piece& p, const Level& l) {
  const Entrance& o = l.out;
  const Base b = Standing(o.at.x, o.at.z, o.turn).On(0, o.y, 0);
  constexpr double w = kDownHalf, end = .6 + kDownSteps * kDownRun, deep = kSill - kDownSteps * kDownRise, hall = end + kDownHall, ceil = deep + kDownHigh, top = kSill + .85;
  Writer f = W(p, Surface::Terrazzo), c = W(p, Surface::ConcreteWall), t = W(p, Surface::Tile), m = W(p, Surface::Metal);
  const auto flat = [&](Writer& q, double u0, double v0, double u1, double v1, double y, bool up) {
    const V3 a[4] = {b.At(u0, y, v0), b.At(u1, y, v0), b.At(u1, y, v1), b.At(u0, y, v1)};
    Face(q, a, {0, up ? 1.0 : -1.0, 0}, {u0, v0, u1, v0, u1, v1, u0, v1}, {1, 1, 1, 1});
  };
  // paving round it, half covered
  Writer g = W(p, Surface::ConcreteFloor);
  g.a = .8f;
  Paint(g, {.46f, .45f, .41f});
  for (int s : {-1, 1}) { Bar(g, b, -.9, -.4, s > 0 ? w : -w - 1.5, end + 1.5, .12, s > 0 ? w + 1.5 : -w); }
  Bar(g, b, end, -.4, -w - .02, end + 1.5, .12, w + .02);
  Paint(g, {.50f, .49f, .45f});
  Bar(g, b, -.9, -.4, -w - .3, -.3, kSill / 2, w + .3);
  Bar(g, b, -.3, -.4, -w - .3, .6, kSill, w + .3);
  // steps
  Paint(f, {.50f, .49f, .46f});
  for (int k = 1; k <= kDownSteps; ++k) {
    const double u = .6 + (k - 1) * kDownRun, y = kSill - k * kDownRise;
    const float dim = static_cast<float>(1 - .015 * k);
    Paint(f, {.50f, .49f, .46f}, static_cast<double>(dim));
    const V3 r[4] = {b.At(u, y, -w), b.At(u, y, w), b.At(u, y + kDownRise, w), b.At(u, y + kDownRise, -w)};
    Face(f, r, b.Dir(1, 0, 0), {-w, -y, w, -y, w, -y - kDownRise, -w, -y - kDownRise}, {1, 1, 1, 1});
    if (k < kDownSteps) flat(f, u, -w, u + kDownRun, w, y, true);
    Paint(m, {.30f, .28f, .20f}); // an edge of brass
    Bar(m, b, u - .035, y + kDownRise, -w + .02, u + .003, y + kDownRise + .006, w - .02, false, 4);
  }
  // the hall below: floor, walls, ceiling, in short lengths so that they can grow dark
  for (double u = end - kDownRun; u < hall - .01; u += 1) {
    const double v = std::min(hall, u + 1);
    Paint(f, {.50f, .49f, .46f});
    flat(f, u, -w, v, 0, deep, true);
    flat(f, u, 0, v, w, deep, true);
  }
  const auto wall = [&](double u0, double u1, double y0, double y1, double z, double n, Tint tint) {
    Paint(t, tint);
    const V3 q[4] = {b.At(u0, y0, z), b.At(u1, y0, z), b.At(u1, y1, z), b.At(u0, y1, z)};
    Face(t, q, b.Dir(0, 0, n), {u0, -y0, u1, -y0, u1, -y1, u0, -y1}, {1, 1, 1, 1});
  };
  for (int s : {-1, 1}) {
    // beside the steps: in columns, each down to the step
    for (int k = 0; k <= kDownSteps; ++k) {
      const double u0 = k ? .6 + (k - 1) * kDownRun : .3, u1 = k == kDownSteps ? end : k ? u0 + kDownRun : .6, y = kSill - k * kDownRise;
      if (k == kDownSteps && u1 - u0 < 1e-6) continue;
      for (double h = y; h < top - .15 - 1e-6;) { const double h1 = std::min(top - .15, h + .9); wall(u0, u1, h, h1, s * w, -s, h > deep + 1.0 && h1 < .3 ? Tint{.62f, .64f, .58f} : Tint{.60f, .62f, .57f}); h = h1; }
    }
    for (double u = end; u < hall - .01; u += 1) {
      const double v = std::min(hall, u + 1);
      wall(u, v, deep, deep + .3, s * w, -s, {.12f, .22f, .20f});
      wall(u, v, deep + .3, deep + 1.9, s * w, -s, {.62f, .64f, .58f});
      wall(u, v, deep + 1.9, deep + 2.0, s * w, -s, {.12f, .22f, .20f});
      wall(u, v, deep + 2.0, ceil, s * w, -s, {.62f, .64f, .58f});
    }
    // the parapet outside
    Paint(c, {.52f, .51f, .47f});
    Bar(c, b, 0, .1, s > 0 ? w + .001 : -w - .25, end + .25, top - .15, s > 0 ? w + .25 : -w - .001);
    Paint(c, {.42f, .41f, .38f});
    Bar(c, b, -.05, top - .15, s > 0 ? w - .04 : -w - .30, end + .30, top, s > 0 ? w + .30 : -w + .04, false, 0);
  }
  Paint(c, {.52f, .51f, .47f});
  Bar(c, b, end + .001, ceil, -w, end + .25, top - .15, w, false, 0);
  Paint(c, {.42f, .41f, .38f});
  Bar(c, b, end - .04, top - .15, -w - .30, end + .30, top, w + .30, false, 0);
  for (double u = end; u < hall - .01; u += 1) { Paint(c, {.50f, .50f, .47f}); flat(c, u, -w, std::min(hall, u + 1), w, ceil, false); }
  { // it goes on, but not for the eye
    Writer d = W(p, Surface::CarTrim);
    Paint(d, {.01f, .01f, .01f});
    const V3 q[4] = {b.At(hall, deep, -w), b.At(hall, deep, w), b.At(hall, ceil, w), b.At(hall, ceil, -w)};
    Face(d, q, b.Dir(-1, 0, 0), {0, 0, 1, 0, 1, 1, 0, 1}, {1, 1, 1, 1});
  }
  // rails
  Writer r = W(p, Surface::Metal);
  Paint(r, {.48f, .47f, .42f});
  for (int s : {-1, 1}) {
    const V3 a = b.At(.3, kSill + .9, s * (w - .09)), e = b.At(end, deep + .9, s * (w - .09));
    Tube(r, a, e, .022, .022, 8);
    Ball(r, a, .022, 8, 4);
    Ball(r, e, .022, 8, 4);
    for (double q : {.1, .5, .9}) { const V3 v = Add(a, Sub(e, a), q); Tube(r, v, Add(v, b.Dir(0, 0, s), .09), .010, .010, 5); }
  }
  // two tubes still burn
  for (double u : {end + 1.6, end + 5.0}) {
    Writer h = W(p, Surface::Metal), q = W(p, Surface::TubeLens);
    Paint(h, {.50f, .50f, .46f});
    Bar(h, b, u - .62, ceil - .06, -.07, u + .62, ceil, .07, false, 8);
    q.r = u < end + 3 ? 1.f : .55f;
    q.g = q.bl = 0;
    Tube(q, b.At(u - .58, ceil - .085, 0), b.At(u + .58, ceil - .085, 0), .016, .016, 8);
  }
  // a post with a round lamp, to be seen across the mud
  for (int s : {-1, 1}) {
    const Base q = b.On(.0, .12, s * (w + .55));
    Paint(r, {.13f, .24f, .20f});
    Lathe(r, q, {{.12, 0}, {.12, .12}, {.05, .22}, {.04, 2.5}, {.09, 2.56}, {.09, 2.62}}, 12);
    Writer v = W(p, Surface::ShadeGlass);
    v.r = s > 0 ? .8f : .05f;
    v.g = v.bl = 0;
    Ball(v, q.At(0, 2.80, 0), .20, 16, 10);
  }
}

} // namespace

// ---------------------------------------------------------------------------------------------------- the ground

namespace {
/** What running water has made of a bank at a place in it. */
struct Rill { double cut = 0, run = 0; }; // m worn away; and 1 in the middle of a rill
/** Water that ran off the flats has cut each bank into rills, a metre or two apart; small ones run together into them on their way down. */
Rill Rilled(const Bank& at, uint32_t seed) {
  Rill out;
  const double d = std::max(0.0, std::min(1.0, at.down)), grown = Ease(d / .34) * (1 - .8 * Ease((d - .70) / .30));
  if (at.who < 0 || grown <= 0) return out;
  const auto luck = [&](int i, uint32_t k) { return Hash(static_cast<uint32_t>(i + 8192), static_cast<uint32_t>(at.who), seed + k) / 4294967296.0; };
  constexpr double kApart = 1.5, kSmall = .34;
  const double s = at.along / kApart;
  const int first = static_cast<int>(std::floor(s));
  double near = 9, to = 0;
  for (int i = first - 1; i <= first + 1; ++i) {
    if (luck(i, 951) < .22) continue;
    const double lie = i + .5 + .8 * (luck(i, 952) - .5), c = lie + .07 * std::sin(6.5 * d + 6.28 * luck(i, 953)), wide = (.07 + .13 * d) * (.65 + .8 * luck(i, 954)), off = std::fabs(s - c) / wide;
    if (std::fabs(s - c) < near) { near = std::fabs(s - c); to = c; }
    if (off >= 1) continue;
    const double in = 1 - off * off;
    out.cut = std::max(out.cut, in * std::sqrt(in) * (.10 + .15 * luck(i, 955)));
    out.run = std::max(out.run, Ease((1 - off) * 1.6));
  }
  // the small ones: where each began at the edge, they lean towards the large one as they come down
  const double from = near < 2 ? to + (s - to) / (1 - .55 * d) : s, t = from * kApart / kSmall;
  const int k = static_cast<int>(std::floor(t));
  for (int i = k - 1; i <= k + 1; ++i) {
    const double c = i + .5 + .7 * (luck(i, 961) - .5) + .10 * std::sin(9 * d + 6.28 * luck(i, 962)), wide = (.16 + .16 * d) * (.7 + .6 * luck(i, 963)), off = std::fabs(t - c) / wide, starts = .5 * luck(i, 964);
    if (off >= 1 || d < starts) continue;
    const double in = (1 - off * off) * Ease((d - starts) / .2);
    out.cut = std::max(out.cut, out.cut * .8 + in * (.022 + .030 * luck(i, 965)));
    out.run = std::max(out.run, .7 * in * in);
  }
  out.cut *= grown;
  out.run *= Ease(d / .15);
  return out;
}

/**
 * The ground of a chunk on a lattice. A square of the chunk is cut into many where a bank runs through it: what a square is
 * cut into there lies where running water has left it, not only as high as it is walked on.
 */
struct Lattice {
  const Level& l;
  P2 o;
  double fine;             // m between its points
  int all, side;           // how many there are along a side but one, and with those round about that are only needed for slopes
  static constexpr int kRound = 4;
  struct Node { float h = 1e9f, along = 0, down = 0; int who = -1; };
  std::vector<Node> node;
  std::vector<float> put;  // where they are in the end
  Lattice(const Level& l_, P2 o_, double fine_, int all_) : l(l_), o(o_), fine(fine_), all(all_), side(all_ + 1 + 2 * kRound), node(static_cast<size_t>(side) * static_cast<size_t>(side)), put(node.size() * 3, 1e9f) {}

  size_t At(int i, int j) const { return static_cast<size_t>(j + kRound) * static_cast<size_t>(side) + static_cast<size_t>(i + kRound); }
  P2 Place(int i, int j) const { return {o.x + i * fine, o.z + j * fine}; }
  const Node& High(int i, int j) {
    Node& q = node[At(i, j)];
    if (q.h < 1e8f) return q;
    const P2 p = Place(i, j);
    Bank in;
    q.h = static_cast<float>(l.Fine(p.x, p.z, &in));
    q.along = static_cast<float>(in.along);
    q.down = static_cast<float>(in.down);
    q.who = in.who;
    return q;
  }
  P2 Slope(int i, int j) {
    const int d = fine < .1 ? 2 : 1;
    return {static_cast<double>(High(i + d, j).h - High(i - d, j).h) / (2 * d * fine), static_cast<double>(High(i, j + d).h - High(i, j - d).h) / (2 * d * fine)};
  }
  V3 Put(int i, int j) {
    float* v = &put[At(i, j) * 3];
    if (v[0] < 1e8f) return {v[0], v[1], v[2]};
    const P2 p = Place(i, j), g = Slope(i, j);
    const Node& q = High(i, j);
    V3 r{p.x, static_cast<double>(q.h), p.z};
    const double steep = plan::Length(g), bank = Ease((steep - .55) / .9);
    if (bank > 0) {
      const Rill w = Rilled({static_cast<double>(q.along), static_cast<double>(q.down), q.who}, l.seed);
      // it gives way in lumps, and sags towards its foot
      const double lumps = .075 * Lumps({r.x * .9, r.y * 1.3, r.z * .9}, l.seed + 31) + .040 * Lumps({r.x * 2.3, r.y * 3.4, r.z * 2.3}, l.seed + 32) + .016 * Lumps({r.x * 6, r.y * 8, r.z * 6}, l.seed + 33);
      const double out = bank * (lumps - w.cut);
      r.x -= g.x / steep * out;
      r.z -= g.z / steep * out;
    }
    v[0] = static_cast<float>(r.x); v[1] = static_cast<float>(r.y); v[2] = static_cast<float>(r.z);
    return r;
  }
  V3 Faces(int i, int j) {
    const V3 n = Cross(Sub(Put(i, j + 1), Put(i, j - 1)), Sub(Put(i + 1, j), Put(i - 1, j)));
    const double len = Length(n);
    return len > 1e-12 ? Times(n, 1 / len) : V3{0, 1, 0};
  }
};
} // namespace

Piece BuildSeaGround(const Level& l, const Daylight& day, int chunk, int detail) {
  Piece out;
  static const int cut[kSeaDetail] = {80, 40, 16}, more[kSeaDetail] = {8, 4, 4}; // squares along a side, and into how many each is cut where it is steep
  const int n = cut[detail], m = more[detail];
  const double step = kSeaChunk / n;
  const P2 o = ChunkAt(chunk);
  Lattice g(l, o, step / m, n * m);
  Writer w = W(out, Surface::Mud);
  Buffer& b = w.b;
  const double skirt = detail ? .7 : .45;
  const bool near = plan::Length(To(l.out.at, o + P2{20, 20})) < 45;

  // which squares a bank runs through, with those next to the chunk
  std::vector<uint8_t> steep(static_cast<size_t>(n + 2) * static_cast<size_t>(n + 2), 0);
  const auto Steep = [&](int i, int j) -> uint8_t& { return steep[static_cast<size_t>(j + 1) * static_cast<size_t>(n + 2) + static_cast<size_t>(i + 1)]; };
  {
    std::vector<float> h(static_cast<size_t>(n + 3) * static_cast<size_t>(n + 3)), mid(static_cast<size_t>(n + 2) * static_cast<size_t>(n + 2));
    for (int j = -1; j <= n + 1; ++j) for (int i = -1; i <= n + 1; ++i) h[static_cast<size_t>(j + 1) * static_cast<size_t>(n + 3) + static_cast<size_t>(i + 1)] = static_cast<float>(l.Fine(o.x + i * step, o.z + j * step));
    for (int j = -1; j <= n; ++j)
      for (int i = -1; i <= n; ++i) {
        const float* q = &h[static_cast<size_t>(j + 1) * static_cast<size_t>(n + 3) + static_cast<size_t>(i + 1)];
        const float c = static_cast<float>(l.Fine(o.x + (i + .5) * step, o.z + (j + .5) * step)), least = std::min({q[0], q[1], q[n + 3], q[n + 4], c}), most = std::max({q[0], q[1], q[n + 3], q[n + 4], c});
        Steep(i, j) = static_cast<double>(most - least) > .22 * std::min(step, 1.0);
      }
  }

  const auto vert = [&](V3 p, V3 nn, double height, double run) {
    const P2 q{p.x, p.z};
    const double h = p.y, slope = std::sqrt(std::max(0.0, 1 - nn.y * nn.y)) / std::max(.05, nn.y);
    const Silt mud = SiltAt(l, q, h, slope, run);
    Paint(w, mud.t);
    w.a = mud.wet;
    w.Push({p.x, height, p.z}, nn, p.x, p.z);
    const drift::V3 li = day.At({p.x, p.y, p.z}, {nn.x, nn.y, nn.z});
    b.sun.insert(b.sun.end(), {static_cast<float>(li.x), static_cast<float>(li.y), static_cast<float>(li.z), 0.f});
  };
  constexpr uint32_t kNone = 0xffffffffu;
  std::vector<uint32_t> name(static_cast<size_t>(g.all + 1) * static_cast<size_t>(g.all + 1), kNone);
  const auto Name = [&](int i, int j) -> uint32_t& { return name[static_cast<size_t>(j) * static_cast<size_t>(g.all + 1) + static_cast<size_t>(i)]; };
  /** Half of what two others are, so that nothing gapes where a square cut into many meets a whole one. */
  const auto between = [&](uint32_t p, uint32_t q, double t) {
    const uint32_t v = static_cast<uint32_t>(b.Verts());
    const auto mix = [&](std::vector<float>& a, size_t k) { for (size_t c = 0; c < k; ++c) { const float x = a[p * k + c], y = a[q * k + c]; a.push_back(static_cast<float>(static_cast<double>(x) + (static_cast<double>(y) - static_cast<double>(x)) * t)); } };
    mix(b.pos, 3); mix(b.nrm, 3); mix(b.uv0, 2); mix(b.uv1, 2); mix(b.col, 4); mix(b.sun, 4);
    float* f = &b.nrm[v * 3];
    const double len = Length({static_cast<double>(f[0]), static_cast<double>(f[1]), static_cast<double>(f[2])});
    for (size_t c = 0; c < 3; ++c) f[c] = static_cast<float>(static_cast<double>(f[c]) / std::max(1e-9, len));
    return v;
  };
  const std::function<uint32_t(int, int)> vertex = [&](int i, int j) {
    if (Name(i, j) != kNone) return Name(i, j);
    const int ci = i / m, cj = j / m, ri = i % m, rj = j % m;
    uint32_t v;
    if (ri && !rj && !(Steep(ci, cj) && Steep(ci, cj - 1))) v = between(vertex(ci * m, j), vertex((ci + 1) * m, j), static_cast<double>(ri) / m);
    else if (!ri && rj && !(Steep(ci, cj) && Steep(ci - 1, cj))) v = between(vertex(i, cj * m), vertex(i, (cj + 1) * m), static_cast<double>(rj) / m);
    else {
      const V3 p = g.Put(i, j);
      const Lattice::Node& q = g.High(i, j);
      v = static_cast<uint32_t>(b.Verts());
      vert(p, g.Faces(i, j), p.y, Rilled({static_cast<double>(q.along), static_cast<double>(q.down), q.who}, l.seed).run);
    }
    Name(i, j) = v;
    return v;
  };
  const auto square = [&](uint32_t p, uint32_t q, uint32_t r, uint32_t s) { // cut the way that follows the ground
    const auto y = [&](uint32_t k) { return static_cast<double>(b.pos[k * 3 + 1]); };
    if (std::fabs(y(p) - y(r)) < std::fabs(y(q) - y(s))) b.idx.insert(b.idx.end(), {p, s, r, p, r, q});
    else b.idx.insert(b.idx.end(), {p, s, q, q, s, r});
  };
  for (int j = 0; j < n; ++j)
    for (int i = 0; i < n; ++i) {
      if (near) { // where the stairs go down
        const double x = o.x + i * step, z = o.z + j * step;
        bool hole = l.InShaft(x + step / 2, z + step / 2, .1);
        for (int c = 0; c < 4; ++c) hole = hole || l.InShaft(x + (c & 1) * step, z + (c >> 1) * step, .05);
        if (hole) continue;
      }
      if (!Steep(i, j)) { square(vertex(i * m, j * m), vertex((i + 1) * m, j * m), vertex((i + 1) * m, (j + 1) * m), vertex(i * m, (j + 1) * m)); continue; }
      for (int y = j * m; y < (j + 1) * m; ++y) for (int x = i * m; x < (i + 1) * m; ++x) square(vertex(x, y), vertex(x + 1, y), vertex(x + 1, y + 1), vertex(x, y + 1));
    }
  // its edges hang down, so that no light comes through between two chunks drawn differently
  for (int e = 0; e < 4; ++e) {
    std::vector<uint32_t> edge;
    for (int k = 0; k <= g.all; ++k) { // always the same way round
      const int t = e < 2 ? k : g.all - k, c = std::min(t / m, n - 1);
      if (t % m && !Steep(e == 1 ? n - 1 : e == 3 ? 0 : c, e == 0 ? 0 : e == 2 ? n - 1 : c)) continue; // a whole square: only its corners
      edge.push_back(vertex(e == 1 ? g.all : e == 3 ? 0 : t, e == 0 ? 0 : e == 2 ? g.all : t));
    }
    const V3 out_{e == 1 ? 1.0 : e == 3 ? -1.0 : 0.0, 0, e == 2 ? 1.0 : e == 0 ? -1.0 : 0.0}; // where the ground falls away inwards its own direction is no good here
    const uint32_t first = static_cast<uint32_t>(b.Verts());
    for (uint32_t from : edge)
      for (int low = 0; low < 2; ++low) {
        const size_t to = between(from, from, 0);
        if (low) b.pos[to * 3 + 1] -= static_cast<float>(skirt);
        V3 f{b.nrm[to * 3], b.nrm[to * 3 + 1], b.nrm[to * 3 + 2]};
        const double in = Dot(f, out_);
        if (in > .02) continue;
        f = {f.x - out_.x * (in - .02), f.y, f.z - out_.z * (in - .02)};
        const double len = Length(f);
        for (size_t c = 0; c < 3; ++c) b.nrm[to * 3 + c] = static_cast<float>((c == 0 ? f.x : c == 1 ? f.y : f.z) / len);
      }
    for (uint32_t i = 0; i + 1 < edge.size(); ++i) { const uint32_t p = first + i * 2; b.idx.insert(b.idx.end(), {p, p + 2, p + 1, p + 1, p + 2, p + 3}); }
  }
  Agree(b, 0);
  return out;
}

Piece BuildSeaThings(const Level& l, const Daylight& day, int chunk) {
  Piece p;
  const P2 o = ChunkAt(chunk);
  if (o.x < 1 || o.x > kSize - kSeaChunk - 1) {
    constexpr double kSlab = 2.5;
    for (double z = o.z; z < o.z + kSeaChunk - .01; z += kSlab) if (Mine(chunk, {Level::WallX(z + kSlab / 2), z + kSlab / 2})) {
      // built where the wall runs, which may be a little left of the map's edge
      Piece one;
      Wall_(one, l, z, z + kSlab);
      Into(p, one, Standing(Level::WallX(z + kSlab / 2) < 0 ? kSize : 0, 0, 0));
    }
    Piece on;
    WallThings(on, l, chunk);
    for (const Steps& s : l.steps) if (Mine(chunk, s.top)) Steps_(on, s);
    if (Mine(chunk, WallAt(l.startZ, -1.05))) Hut(on, l);
    // these stand where their own numbers say: into the map
    for (int s = 0; s < kSurfaces; ++s) {
      Buffer& b = on.surf[static_cast<size_t>(s)];
      if (o.x > 1) for (size_t k = 0; k < b.Verts(); ++k) if (b.pos[k * 3] < 300) b.pos[k * 3] += static_cast<float>(kSize);
    }
    Into(p, on, Base());
  }
  for (const Crossing& c : l.crossings) if (Mine(chunk, c.at)) Way_(p, l, c);
  for (const Ship& s : l.ships) if (!s.floats && Mine(chunk, s.at)) {
    Piece one;
    Ship_(one, s);
    if (!l.trails.empty() && &s == &l.ships[static_cast<size_t>(l.trails[0].ship)]) { // where a back went along it
      const int side = s.roll > 0 ? -1 : 1;
      Rng r(Hash(s.look, 1, 942));
      for (int k = 0; k < 7; ++k) {
        const double t = (r.Range(-.55, .55)) / (kShipLong / 2 * s.size), q = r.Range(.30, .52);
        V3 a = HullAt(t, q, s.size);
        const V3 up = Sub(HullAt(t, q + .03, s.size), a);
        V3 n{0, -up.z, up.y};
        const double nl = Length(n);
        n = {0, n.y / nl, n.z / nl};
        const double ul = Length(up);
        V3 v{0, -up.y / ul, -up.z / ul};
        if (side < 0) { a.z = -a.z; n.z = -n.z; v.z = -v.z; }
        const double big = k < 3 ? .34 : .2;
        Mark(one, k < 3 ? kStainScuff : kStainShade, Add(a, n, .02 + .002 * k), {big * (k < 3 ? 1.3 : 1), 0, 0}, {0, v.y * big, v.z * big}, n, 1);
      }
      Writer w = W(one, Surface::Mud);
      Paint(w, {.50f, .45f, .37f});
      w.a = .2f;
      for (int k = 0; k < 16; ++k) { // and left some of the mud on it
        const double u = r.Range(-.5, .5) / (kShipLong / 2 * s.size), high = r.Range(.30, .5);
        V3 a = HullAt(u, high, s.size);
        a.z *= side;
        Ball(w, a, r.Range(.025, .07), 7, 4);
      }
    }
    Into(p, one, Standing(s.at.x, s.at.z, s.turn).On(0, s.lie, 0).Tip(s.roll));
  }
  for (const Thing& t : l.things) {
    if (!Mine(chunk, t.at)) continue;
    Thing_(p, l, t);
    // what is small stands in its own dark, or it would seem to float (against a car lies mud)
    static const double wide[] = {0, .55, .42, 0, 1.15, .9, 0, 1.15, .85, .62, 1.2, 1.0, .85, .42}, deep[] = {0, .55, .42, 0, 1.15, .7, 1.1, .8, .85, .62, .6, .9, .45, .42};
    if (wide[t.kind] <= 0) continue;
    const P2 g = l.Rise(t.at.x, t.at.z), u = P2{std::cos(t.turn), std::sin(t.turn)}, v = plan::Left(u);
    const double nl = std::sqrt(1 + g.x * g.x + g.z * g.z), w = wide[t.kind] * t.size * 1.25, d = deep[t.kind] * t.size * 1.25, y = l.Fine(t.at.x, t.at.z);
    if (std::hypot(g.x, g.z) > .5) continue;
    for (int k = 0; k < 2; ++k) { // two across each other: no corners
      const P2 a = k ? (u + v) * .72 : u, c = k ? (v - u) * .72 : v;
      Mark(p, kStainShade, {t.at.x, y + .012 + .003 * k, t.at.z}, {a.x * w, (a.x * g.x + a.z * g.z) * w, a.z * w}, {c.x * d, (c.x * g.x + c.z * g.z) * d, c.z * d}, {-g.x / nl, 1 / nl, -g.z / nl}, .40);
    }
  }
  Daylit(p, day);
  if (Mine(chunk, l.out.at)) {
    Piece d;
    Down_(d, l);
    Settle(d);
    const Base b = Standing(l.out.at.x, l.out.at.z, l.out.turn).On(0, l.out.y, 0);
    constexpr double end = .6 + kDownSteps * kDownRun, deep = kSill - kDownSteps * kDownRise;
    // the day falls in as far as it can, and two tubes give the rest
    for (int s = 0; s < kSurfaces; ++s) {
      Buffer& q = d.surf[static_cast<size_t>(s)];
      if (q.Empty()) continue;
      Refine(q, .8);
      q.sun.resize(q.Verts() * 4);
      q.way.assign(q.Verts() * 3, 0.f);
      const bool lamp = IsLens(static_cast<Surface>(s));
      for (size_t k = 0; k < q.Verts(); ++k) {
        const V3 at{q.pos[k * 3], q.pos[k * 3 + 1], q.pos[k * 3 + 2]}, n{q.nrm[k * 3], q.nrm[k * 3 + 1], q.nrm[k * 3 + 2]};
        const V3 e = Sub(at, b.o);
        const double u = Dot(e, b.x), v = Dot(e, b.z), y = e.y;
        const bool in = std::fabs(v) < kDownHalf + .005 && u > .2 && !(y > kSill + .8) && !(u > end + .02 && y > deep + kDownHigh + .02);
        drift::V3 li{85, 85, 85}, led;
        if (!lamp && !in) li = day.At({at.x, at.y, at.z}, {n.x, n.y, n.z}, &led);
        else if (!lamp) {
          double far = 0; // how much of the sky is seen from here
          if (u < end) { const double down = kSill + .85 - y; far = .85 / (1 + .55 * down) * (.55 + .45 * std::max(0.0, n.y)) + .12 * std::max(0.0, Dot(n, b.x) * -1); }
          else far = .20 / (1 + .9 * (u - end) * (u - end));
          li = drift::V3{46, 48, 50} * far;
          for (double tube : {end + 1.6, end + 5.0}) for (double p2 : {-.4, 0.0, .4}) {
            const V3 g = Sub(b.At(tube + p2, deep + kDownHigh - .12, 0), at);
            const double r2 = std::max(.09, Dot(g, g)), c = std::max(0.0, Dot(g, n) / std::sqrt(r2));
            const double power = tube < end + 3 ? 1.0 : .55, glow = power * (15 * c / r2 + 1.6 / (1 + r2));
            li = li + drift::V3{.95, 1, .90} * glow;
            if (c > 0) led = led + drift::V3{g.x, g.y, g.z} * (power * 15 / (r2 * std::sqrt(r2)) * std::min(1.0, c / .12));
          }
          li = li + drift::V3{.8, .85, .8};
        }
        q.sun[k * 4] = static_cast<float>(li.x);
        q.sun[k * 4 + 1] = static_cast<float>(li.y);
        q.sun[k * 4 + 2] = static_cast<float>(li.z);
        q.sun[k * 4 + 3] = lamp ? 0.f : BySun(led, li);
        const drift::V3 way = lamp ? drift::V3{} : WayOf(led, {n.x, n.y, n.z}, li);
        for (int c = 0; c < 3; ++c) q.way[k * 3 + static_cast<size_t>(c)] = static_cast<float>(way[c]);
      }
      Buffer& t = p.surf[static_cast<size_t>(s)];
      const uint32_t first = static_cast<uint32_t>(t.Verts());
      t.pos.insert(t.pos.end(), q.pos.begin(), q.pos.end());
      t.nrm.insert(t.nrm.end(), q.nrm.begin(), q.nrm.end());
      t.uv0.insert(t.uv0.end(), q.uv0.begin(), q.uv0.end());
      t.uv1.insert(t.uv1.end(), q.uv1.begin(), q.uv1.end());
      t.col.insert(t.col.end(), q.col.begin(), q.col.end());
      t.sun.insert(t.sun.end(), q.sun.begin(), q.sun.end());
      t.way.insert(t.way.end(), q.way.begin(), q.way.end());
      for (uint32_t i : q.idx) t.idx.push_back(first + i);
    }
  }
  return p;
}

// ---------------------------------------------------------------------------------------------------- footprints

namespace {
/** One print: a hollow with a rim. There is no hole in the ground: it is shaded as if there were. */
void Print_(Buffer& b, const Level& l, const Daylight& day, const Print& o) {
  Writer w{b, RepeatMetres(Surface::Mud)};
  const double cs = std::cos(o.turn), sn = std::sin(o.turn), k = o.size;
  // x to the right of the foot, z towards the heel; toes along -z turned by `turn`
  const auto place = [&](double x, double z) { return P2{o.at.x + (x * cs - z * -sn) * k, o.at.z + (x * -sn + z * cs) * k}; };
  const bool planks = o.y > l.High(o.at.x, o.at.z) + .1;
  const P2 g = planks ? P2{0, 0} : l.Rise(o.at.x, o.at.z);
  const auto high = [&](P2 q) { return planks ? o.y : l.Fine(q.x, q.z); };
  const double in = o.left ? 1 : -1; // where the arch is
  const drift::V3 lit = day.At({o.at.x, o.y, o.at.z}, {0, 1, 0});
  struct Part { double z, hx, hz; double deep; bool sole; };
  const Part parts[2] = {{-.055, .048, .092, o.toe, true}, {.098, .035, .042, o.heel, false}};
  for (const Part& q : parts) {
    constexpr int n = 14;
    const double deep = std::max(.1, std::min(2.0, q.deep));
    const uint32_t first = static_cast<uint32_t>(b.Verts());
    const auto push = [&](double x, double z, double up, double nx, double nz, double dark, double wet) {
      const P2 at = place(x, z);
      const V3 tilt{nx * cs - nz * -sn - g.x, 1, nx * -sn + nz * cs - g.z};
      const double nl = Length(tilt);
      const V3 m{tilt.x / nl, tilt.y / nl, tilt.z / nl};
      Paint(w, planks ? Tint{.38f, .34f, .28f} : Tint{.47f, .42f, .345f}, dark);
      w.a = static_cast<float>(wet);
      w.Push({at.x, high(at) + up, at.z}, m, at.x, at.z);
      const double sun = std::max(0.0, m.x * day.from.x + m.y * day.from.y + m.z * day.from.z) - day.from.y;
      const double s = std::max(.35, 1 + sun * .8);
      b.sun.insert(b.sun.end(), {static_cast<float>(lit.x * s), static_cast<float>(lit.y * s), static_cast<float>(lit.z * s), 0.f});
    };
    // rings from the middle out: bottom, wall, crest, outside
    static const double ring[5] = {0, .72, 1.0, 1.22, 1.62};
    const double lift = .004 + .005 * deep;
    for (int j = 0; j < 5; ++j)
      for (int i = 0; i < n; ++i) {
        const double a = 2 * kPi * i / n, x = std::cos(a), z = std::sin(a);
        const double waist = q.sole ? 1 - .20 * std::max(0.0, z) - (x * in > 0 ? .22 * std::max(0.0, z + .2) : 0) : 1;
        const double slope = j == 1 ? .55 * deep : j == 2 ? .75 * deep : j == 3 ? -.10 : -.34 * deep;
        const double shade = j == 0 ? 1 - .20 * deep : j == 1 ? 1 - .24 * deep : j == 2 ? 1 - .12 * deep : 1.03;
        push(x * q.hx * ring[j] * waist, q.z + z * q.hz * ring[j], j < 2 ? .0035 : j == 2 ? lift : j == 3 ? lift * 1.05 : -.004, j ? -x * slope : 0, j ? -z * slope : 0, std::max(.4, shade), j < 2 ? .22 + .40 * deep : .2);
      }
    for (uint32_t j = 0; j < 4; ++j)
      for (uint32_t i = 0; i < static_cast<uint32_t>(n); ++i) {
        const uint32_t i1 = (i + 1) % static_cast<uint32_t>(n), p = first + j * n + i, r = first + j * n + i1, s = p + n, t = r + n;
        if (j) b.idx.insert(b.idx.end(), {p, r, t, p, t, s});
        else b.idx.insert(b.idx.end(), {p, t, s});
      }
  }
}
} // namespace

bool AnySeaPrints(const Level& l, int chunk) {
  for (const Trail& t : l.trails) for (const Print& o : t.prints) if (Mine(chunk, o.at)) return true;
  return false;
}
Piece BuildSeaPrints(const Level& l, const Daylight& day, int chunk, bool washed) {
  Piece p;
  for (const Trail& t : l.trails)
    for (const Print& o : t.prints)
      if (o.y > -50 && Mine(chunk, o.at) && !(washed && o.y < kFlood + .06)) Print_(p.surf[static_cast<size_t>(Surface::Mud)], l, day, o);
  return p;
}
Piece BuildPrints(const Level& l, const Daylight& day, const std::vector<Print>& all, size_t from, size_t to) {
  Piece p;
  for (size_t k = from; k < std::min(to, all.size()); ++k) Print_(p.surf[static_cast<size_t>(Surface::Mud)], l, day, all[k]);
  return p;
}

// ---------------------------------------------------------------------------------------------------- water, sky, what floats

Piece BuildSeaWater() {
  Piece p;
  Writer w = W(p, Surface::Sea);
  Paint(w, {.30f, .31f, .28f});
  constexpr int n = 8;
  for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) w.Up(i * kSeaChunk / n, j * kSeaChunk / n, (i + 1) * kSeaChunk / n, (j + 1) * kSeaChunk / n, 0);
  Buffer& b = w.b;
  b.sun.resize(b.Verts() * 4);
  for (size_t k = 0; k < b.Verts(); ++k) { b.sun[k * 4] = 44; b.sun[k * 4 + 1] = 46; b.sun[k * 4 + 2] = 47; b.sun[k * 4 + 3] = 0; }
  return p;
}
Piece BuildSeaSky() { // so far off that nothing of it is left but the mist
  Piece p;
  Writer w = W(p, Surface::Plaster);
  Paint(w, {.8f, .8f, .8f});
  constexpr int nu = 25, nv = 9;
  std::vector<V3> at;
  for (int j = 0; j < nv; ++j) for (int i = 0; i < nu; ++i) { const double a = 2 * kPi * (i % (nu - 1)) / (nu - 1), e = (-.12 + 1.12 * j / (nv - 1)) * kPi / 2; at.push_back({900 * std::cos(a) * std::cos(e), 900 * std::sin(e), 900 * std::sin(a) * std::cos(e)}); }
  Skin(w, at, nu, nv, {}, true);
  Buffer& b = w.b;
  b.sun.assign(b.Verts() * 4, 50.f);
  for (size_t k = 3; k < b.sun.size(); k += 4) b.sun[k] = 0; // nothing shines on it
  b.way.assign(b.Verts() * 3, 0.f);
  return p;
}
namespace {
/** Light for something in open water: nothing near it takes any. */
void Afloat(Piece& p, const Daylight& day) {
  Bleach(p);
  Settle(p);
  for (int s = 0; s < kSurfaces; ++s) {
    Buffer& b = p.surf[static_cast<size_t>(s)];
    if (b.Empty()) continue;
    Refine(b, 1.6);
    b.sun.resize(b.Verts() * 4);
    b.way.resize(b.Verts() * 3);
    for (size_t k = 0; k < b.Verts(); ++k) {
      const drift::V3 n{b.nrm[k * 3], b.nrm[k * 3 + 1], b.nrm[k * 3 + 2]};
      const double ny = n.y, up = .5 + .5 * ny, face = std::max(0.0, ny * day.from.y + .35 * std::hypot(n.x, n.z));
      const double a = up * (.86 + .14 * std::min(1.0, static_cast<double>(b.pos[k * 3 + 1]))) + (1 - up) * .26;
      b.sun[k * 4] = static_cast<float>(day.sky.x * a + day.sun.x * face);
      b.sun[k * 4 + 1] = static_cast<float>(day.sky.y * a + day.sun.y * face);
      b.sun[k * 4 + 2] = static_cast<float>(day.sky.z * a + day.sun.z * face);
      b.sun[k * 4 + 3] = static_cast<float>(glow::Tone(day.sun) * face / std::max(1e-6, glow::Tone(day.sky * a + day.sun * face)));
      const drift::V3 way = WayOf(drift::V3{0, .3 * glow::Tone(day.sky) + day.from.y * glow::Tone(day.sun), 0}, n, day.sky * a + day.sun * face);
      for (int c = 0; c < 3; ++c) b.way[k * 3 + static_cast<size_t>(c)] = static_cast<float>(way[c]);
    }
  }
}
} // namespace
Piece BuildSeaBarge(const Crossing& c, const Daylight& day) { Piece p; Barge_(p, c); Afloat(p, day); return p; }
Piece BuildSeaShip(const Ship& s, const Daylight& day) { Piece p; Ship_(p, s); Afloat(p, day); return p; }
Piece BuildHull(uint32_t look, double size) { Piece p; Ship s; s.size = size; s.look = look; Ship_(p, s); return p; }

} // namespace mesh
} // namespace yr
