#include "Mesh/YRDriftMesh.h"

#include "Core/YRDriftLight.h"
#include "Core/YRDriftWalk.h"
#include "Mesh/YRStage.h"

#include <algorithm>
#include <cmath>

namespace yr {
namespace mesh {

using drift::Facet;
using drift::Look;
using drift::Map;
using drift::V3;
using drift::DirOf;
using drift::LightAt;

namespace {
constexpr double kLap = 0.0012;    // faces reach this far past their edges, so that no light shows between two of them (m)
constexpr double kNear = 0.05, kFaint = 0.14; // light this close to a straight line between two places needs none between them
const V3 kLampGlow{190, 176.7, 144.4};   // cd/m2

/** Which rows (or columns) of a field are needed. `at(k)` is where row k lies, `off(k, a, b)` how far off it is from the line between rows a and b. */
template <class Off> void Needed(int a, int b, Off&& off, std::vector<char>& keep) {
  if (b - a < 2) return;
  int worst = -1; double most = 1;
  for (int k = a + 1; k < b; ++k) { const double o = off(k, a, b); if (o > most) { most = o; worst = k; } }
  if (worst < 0) return;
  keep[static_cast<size_t>(worst)] = 1;
  Needed(a, worst, off, keep);
  Needed(worst, b, off, keep);
}
double Apart(V3 p, V3 q) { // how much two lights differ, in what can be told apart
  double most = 0;
  for (int c = 0; c < 3; ++c) most = std::max(most, std::fabs(p[c] - q[c]) / (kFaint + kNear * std::max(p[c], q[c])));
  return most;
}

void Put(Buffer& b, V3 p, V3 n, double u, double v, double mu, double mv, V3 light, float mist, V3 way = {}) {
  b.pos.insert(b.pos.end(), {static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z)});
  b.nrm.insert(b.nrm.end(), {static_cast<float>(n.x), static_cast<float>(n.y), static_cast<float>(n.z)});
  b.uv0.insert(b.uv0.end(), {static_cast<float>(u), static_cast<float>(v)});
  b.uv1.insert(b.uv1.end(), {static_cast<float>(mu), static_cast<float>(mv)});
  b.col.insert(b.col.end(), {1.f, 1.f, 1.f, 1.f});
  b.sun.insert(b.sun.end(), {static_cast<float>(light.x), static_cast<float>(light.y), static_cast<float>(light.z), mist});
  b.way.insert(b.way.end(), {static_cast<float>(way.x), static_cast<float>(way.y), static_cast<float>(way.z)});
}
/** The quad over vertices i, j, k, l (round it either way), seen from where `n` points. */
void Quad(Buffer& b, uint32_t i, uint32_t j, uint32_t k, uint32_t l, V3 n) {
  const auto P = [&](uint32_t q) { return V3{b.pos[q * 3], b.pos[q * 3 + 1], b.pos[q * 3 + 2]}; };
  if (Dot(Cross(P(j) - P(i), P(k) - P(i)), n) < 0) std::swap(j, l);
  b.idx.insert(b.idx.end(), {i, j, k, i, k, l});
}

/** A facet as it is drawn: `now` is where it is, `lit` the one its light is known for (the same, but for shards that have moved). */
void Draw(Piece& out, const Map& m, const Facet& now, const Facet& lit) {
  if (now.look == Look::None) return;
  const Surface s = DrawnWith(now.look);
  Buffer& b = out.surf[static_cast<size_t>(s)];
  const V3 n = DirOf(now.dir), tu = DirOf(now.tu), tv = DirOf(now.tv), mean = TextureMean(s);
  const auto Tone = [&](V3 l) { return V3{l.x / mean.x, l.y / mean.y, l.z / mean.z}; };

  if (now.look == Look::Lamp) {
    // the lens texture runs once over the panel: across its short side, and along its long one
    const uint32_t first = static_cast<uint32_t>(b.Verts());
    for (int k = 0; k < 4; ++k) {
      const double x = k == 1 || k == 2, y = k >= 2;
      const V3 p = now.At(x * now.w, y * now.h);
      Put(b, p, n, now.w < now.h ? x : y, now.w < now.h ? y : x, 0, 0, Tone(kLampGlow), 1);
    }
    Quad(b, first, first + 1, first + 2, first + 3, n);
    return;
  }

  const int nu = lit.nu, nv = lit.nv;
  const auto L = [&](int i, int j) { return m.light[lit.light + static_cast<size_t>(j) * lit.nu + static_cast<size_t>(i)]; };
  // a shard that has moved is lit as it was, and leans as it does now: the two only differ by size
  const auto Way = [&](int i, int j) { const size_t at = lit.light + static_cast<size_t>(j) * lit.nu + static_cast<size_t>(i); return at < m.led.size() ? WayOf(m.led[at], n, m.light[at]) : V3{}; };
  std::vector<char> cols(static_cast<size_t>(nu)), rows(static_cast<size_t>(nv));
  cols.front() = cols.back() = rows.front() = rows.back() = 1;
  const V3 al = Albedo(now.look) * static_cast<double>(now.shade);
  const auto Seen = [&](V3 l) { return V3{l.x * al.x, l.y * al.y, l.z * al.z}; };
  Needed(0, nu - 1, [&](int k, int a, int c) {
    const double t = (LightAt(k, nu, lit.w) - LightAt(a, nu, lit.w)) / (LightAt(c, nu, lit.w) - LightAt(a, nu, lit.w));
    double most = 0;
    for (int j = 0; j < nv; ++j) most = std::max(most, Apart(Seen(L(k, j)), Seen(L(a, j) * (1 - t) + L(c, j) * t)));
    return most;
  }, cols);
  Needed(0, nv - 1, [&](int k, int a, int c) {
    const double t = (LightAt(k, nv, lit.h) - LightAt(a, nv, lit.h)) / (LightAt(c, nv, lit.h) - LightAt(a, nv, lit.h));
    double most = 0;
    for (int i = 0; i < nu; ++i) most = std::max(most, Apart(Seen(L(i, k)), Seen(L(i, a) * (1 - t) + L(i, c) * t)));
    return most;
  }, rows);

  // left out one way and the other, the two may add up: then all of them stay
  std::vector<int> ci, rj;
  for (int i = 0; i < nu; ++i) if (cols[static_cast<size_t>(i)]) ci.push_back(i);
  for (int j = 0; j < nv; ++j) if (rows[static_cast<size_t>(j)]) rj.push_back(j);
  bool far = false;
  for (size_t y = 0; y + 1 < rj.size() && !far; ++y)
    for (size_t x = 0; x + 1 < ci.size() && !far; ++x)
      for (int j = rj[y]; j <= rj[y + 1] && !far; ++j)
        for (int i = ci[x]; i <= ci[x + 1] && !far; ++i) {
          const double u0 = LightAt(ci[x], nu, lit.w), v0 = LightAt(rj[y], nv, lit.h);
          const double s0 = (LightAt(i, nu, lit.w) - u0) / (LightAt(ci[x + 1], nu, lit.w) - u0), t0 = (LightAt(j, nv, lit.h) - v0) / (LightAt(rj[y + 1], nv, lit.h) - v0);
          const V3 l = (L(ci[x], rj[y]) * (1 - s0) + L(ci[x + 1], rj[y]) * s0) * (1 - t0) + (L(ci[x], rj[y + 1]) * (1 - s0) + L(ci[x + 1], rj[y + 1]) * s0) * t0;
          far = Apart(Seen(L(i, j)), Seen(l)) > 1.8;
        }
  if (far) { std::fill(cols.begin(), cols.end(), char(1)); std::fill(rows.begin(), rows.end(), char(1)); }

  const uint32_t first = static_cast<uint32_t>(b.Verts());
  const double rep = RepeatMetres(s), su = now.w / lit.w, sv = now.h / lit.h;
  uint32_t wide = 0;
  for (char c : cols) wide += c != 0;
  uint32_t high = 0;
  for (int j = 0; j < nv; ++j) {
    if (!rows[static_cast<size_t>(j)]) continue;
    ++high;
    for (int i = 0; i < nu; ++i) {
      if (!cols[static_cast<size_t>(i)]) continue;
      const double x = LightAt(i, nu, lit.w) * su + (i == 0 ? -kLap : i == nu - 1 ? kLap : 0);
      const double y = LightAt(j, nv, lit.h) * sv + (j == 0 ? -kLap : j == nv - 1 ? kLap : 0);
      const V3 p = now.At(x, y);
      // a shard's pattern belongs to the shard: it does not run over it as it moves
      const V3 q = lit.At(x / su, y / sv);
      const double u = Dot(q, tu), v = -Dot(q, tv);
      Put(b, p, n, u / rep, v / rep, u / kMacroRepeat, v / kMacroRepeat, Tone(Seen(L(i, j))), 1, Way(i, j));
    }
  }
  for (uint32_t j = 0; j + 1 < high; ++j)
    for (uint32_t i = 0; i + 1 < wide; ++i) {
      const uint32_t k = first + j * wide + i;
      Quad(b, k, k + 1, k + wide + 1, k + wide, n);
    }
}
} // namespace

Surface DrawnWith(Look look) {
  switch (look) {
    case Look::Blue: case Look::Navy: case Look::Seat: return Surface::PileCarpet;
    case Look::Carpet: return Surface::Carpet;
    case Look::Paper: return Surface::Wallpaper;
    case Look::Tiles: return Surface::CeilingTile;
    case Look::Wood: return Surface::Wood;
    case Look::Concrete: case Look::Screed: return Surface::ConcreteWall;
    case Look::Lamp: return Surface::TrofferLens;
    default: return Surface::Plaster;
  }
}

V3 TextureMean(Surface s) {
  switch (s) {
    case Surface::Wallpaper: return {.555, .471, .236};
    case Surface::Carpet: return {.152, .114, .061};
    case Surface::CeilingTile: return {.681, .612, .432};
    case Surface::Wood: return {.401, .329, .258};
    case Surface::ConcreteWall: return {.390, .380, .356};
    case Surface::Plaster: return {.666, .654, .617};
    case Surface::TrofferLens: return {.733, .714, .615};
    case Surface::PileCarpet: return {.299, .299, .302};
    case Surface::Paper: return {.669, .601, .434};
    default: return {1, 1, 1};
  }
}

drift::Box3 DriftCells::BoxOf(int cell) const {
  const V3 lo{from.x + cell % nx * kWide, from.y + cell / nx % ny * kHigh, from.z + cell / (nx * ny) * kWide};
  return {lo, lo + V3{kWide, kHigh, kWide}};
}
double DriftCells::Gap(int cell, V3 p) const {
  const drift::Box3 b = BoxOf(cell);
  V3 d;
  for (int a = 0; a < 3; ++a) d[a] = std::max(0.0, std::max(b.lo[a] - p[a], p[a] - b.hi[a]));
  return Length(d);
}

DriftCells CellsOf(const Map& m) {
  DriftCells c;
  V3 lo{1e9, 1e9, 1e9}, hi{-1e9, -1e9, -1e9};
  for (const Facet& f : m.facets) for (int a = 0; a < 3; ++a) { lo[a] = std::min(lo[a], f.Mid()[a]); hi[a] = std::max(hi[a], f.Mid()[a]); }
  if (m.facets.empty()) { c.facets.resize(1); return c; }
  c.from = lo;
  c.nx = 1 + static_cast<int>((hi.x - lo.x) / DriftCells::kWide);
  c.ny = 1 + static_cast<int>((hi.y - lo.y) / DriftCells::kHigh);
  c.nz = 1 + static_cast<int>((hi.z - lo.z) / DriftCells::kWide);
  c.facets.resize(static_cast<size_t>(c.Count()));
  for (size_t i = 0; i < m.facets.size(); ++i) {
    const V3 p = m.facets[i].Mid() - lo;
    const int x = static_cast<int>(p.x / DriftCells::kWide), y = static_cast<int>(p.y / DriftCells::kHigh), z = static_cast<int>(p.z / DriftCells::kWide);
    c.facets[static_cast<size_t>((z * c.ny + y) * c.nx + x)].push_back(static_cast<int>(i));
  }
  return c;
}

Piece BuildDriftCell(const Map& m, const DriftCells& cells, int cell) {
  Piece out;
  for (int i : cells.facets[static_cast<size_t>(cell)]) Draw(out, m, m.facets[static_cast<size_t>(i)], m.facets[static_cast<size_t>(i)]);
  Settle(out);
  return out;
}

Piece BuildDriftPicture(const Map& m, int picture) {
  Piece out;
  const drift::Picture& p = m.pictures[static_cast<size_t>(picture)];
  for (size_t i = 0; i < m.shardFacets.size(); ++i) {
    if (m.shardOf[i].first != picture) continue;
    const drift::Shard& s = p.shards[static_cast<size_t>(m.shardOf[i].second)];
    const double q = FarNow(p, s) / s.far; // shardFacets are where the shard is at first
    Facet now = m.shardFacets[i];
    now.o = p.eye.o + (now.o - p.eye.o) * q;
    now.w *= q; now.h *= q;
    Draw(out, m, now, m.shardFacets[i]);
  }
  Settle(out);
  return out;
}

Buffer BuildDriftSheets(const Map& m, V3 eye, double within, double time) {
  Buffer b;
  const V3 mean = TextureMean(Surface::Paper);
  for (const drift::Sheet& s : m.sheets) {
    const drift::Leaf l = LeafAt(s, time);
    if (l.size < 0.02 || Length(l.at - eye) > within) continue;
    // as light as the mist that is all round it, a little more on the side towards the sky of it
    constexpr int kPages[] = {kSheetNote, kSheetLetter, kSheetMusic, kSheetNotice};
    const int cell = kPages[s.cell & 3];
    const double wide = SheetMetres(cell) * 1.25 * l.size;
    const V3 u = l.u * wide, v = l.v * wide, n = Unit(Cross(l.u, l.v));
    const V3 g = drift::Glow(n * (n.y < 0 ? -1.0 : 1.0), l.at.y), al = Albedo(Look::Sheet);
    const V3 light{g.x * al.x / mean.x, g.y * al.y / mean.y, g.z * al.z / mean.z};
    const uint32_t first = static_cast<uint32_t>(b.Verts());
    const double cu = cell % kSheetCols, cv = cell / kSheetCols;
    for (int k = 0; k < 4; ++k) {
      const double x = k == 1 || k == 2, y = k >= 2;
      Put(b, l.at + u * (x - .5) + v * (y - .5), n, (cu + x) / kSheetCols, (cv + 1 - y) / kSheetRows, 0, 0, light, 1);
    }
    Quad(b, first, first + 1, first + 2, first + 3, n);
  }
  return b;
}

Buffer BuildDriftSky() {
  Buffer b;
  constexpr int kRound = 16, kUp = 8;
  constexpr double kPi = 3.14159265358979323846;
  for (int j = 0; j <= kUp; ++j)
    for (int i = 0; i <= kRound; ++i) {
      const double a = 2 * kPi * i / kRound, e = kPi * j / kUp;
      const V3 p{std::sin(e) * std::cos(a), std::cos(e), std::sin(e) * std::sin(a)};
      Put(b, p, p * -1.0, 0, 0, 0, 0, {1, 1, 1}, 0);
    }
  for (int j = 0; j < kUp; ++j)
    for (int i = 0; i < kRound; ++i) {
      const uint32_t k = static_cast<uint32_t>(j * (kRound + 1) + i), w = kRound + 1;
      const V3 p{b.pos[k * 3] + b.pos[(k + w + 1) * 3], b.pos[k * 3 + 1] + b.pos[(k + w + 1) * 3 + 1], b.pos[k * 3 + 2] + b.pos[(k + w + 1) * 3 + 2]};
      // at the poles one side has no length; the triangle on it is left out
      const V3 in = p * -1.0;
      const auto At = [&](uint32_t q) { return V3{b.pos[q * 3], b.pos[q * 3 + 1], b.pos[q * 3 + 2]}; };
      const auto Tri = [&](uint32_t x, uint32_t y, uint32_t z) {
        const V3 c = Cross(At(y) - At(x), At(z) - At(x));
        if (Length(c) < 1e-6) return;
        if (Dot(c, in) < 0) std::swap(y, z);
        b.idx.insert(b.idx.end(), {x, y, z});
      };
      Tri(k, k + 1, k + w + 1);
      Tri(k, k + w + 1, k + w);
    }
  return b;
}

} // namespace mesh
} // namespace yr
