// Faces in the same place, looking the same way, would be drawn now one and now the other: they flicker with every
// step. Things are put together from boxes, and where two of them meet in a corner such faces are hard to avoid; so
// every finished piece goes through here, and of two such faces the smaller is moved out by a hair.
#include "Mesh/YRRegionMesh.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace yr {
namespace mesh {

namespace {
constexpr double kApart = .00025;  // a quarter of a millimetre: far more than the graphics card's error, less than a pixel half a metre away
constexpr double kNear = .001;     // faces further apart than this have nothing to do with each other
constexpr double kCovers = 4e-6;   // m2 in common
constexpr double kThin = .0002;    // and a strip thinner than this is only an edge where two floors meet at a slant

/** A flat face with corners of its own (or a sheet of them). */
struct Flat {
  double n[3] = {0, 0, 0}, d = 0, now = 0, lo[2] = {1e9, 1e9}, hi[2] = {-1e9, -1e9}, area = 0;
  uint32_t tri = 0, tris = 0, buffer = 0; // its triangles, together in `tri`
};
/** By the way a face looks, roughly, and then by how far out it lies. */
struct Key { uint64_t way; float d; uint32_t face; };
struct P2f { double x, y; };
struct Tri { P2f q[3], lo, hi; };

/** Whatever their size: a stain lies on what it stains, and what is hung up or stuck on hides the stain. */
int Rank(uint32_t buffer) {
  switch (static_cast<Surface>(buffer)) {
    case Surface::Stain: return 1;
    case Surface::Paper: case Surface::Picture: case Surface::Poster: case Surface::Plate: case Surface::Panes: case Surface::WindowGlass: case Surface::Display: case Surface::SignBox: return 2;
    default: return 0;
  }
}

/** What two triangles have in common, m2; nothing, where they only touch. */
double Common(const P2f* a, const P2f* b) {
  P2f w[9], o[9];
  int n = 3;
  std::copy(a, a + 3, w);
  const double turn = (b[1].x - b[0].x) * (b[2].y - b[0].y) - (b[1].y - b[0].y) * (b[2].x - b[0].x) < 0 ? -1 : 1;
  for (int k = 0; k < 3 && n; ++k) {
    const P2f p = b[k], q = b[(k + 1) % 3];
    const auto in = [&](P2f x) { return turn * ((q.x - p.x) * (x.y - p.y) - (q.y - p.y) * (x.x - p.x)); };
    int m = 0;
    for (int j = 0; j < n; ++j) {
      const P2f x = w[j], y = w[(j + 1) % n];
      const double s = in(x), t = in(y);
      if (s >= 0) o[m++] = x;
      if ((s >= 0) != (t >= 0)) { const double u = s / (s - t); o[m++] = {x.x + (y.x - x.x) * u, x.y + (y.y - x.y) * u}; }
    }
    n = m;
    std::copy(o, o + n, w);
  }
  if (n < 3) return 0;
  double area = 0;
  P2f lo = w[0], hi = w[0];
  for (int j = 0; j < n; ++j) {
    area += w[j].x * w[(j + 1) % n].y - w[j].y * w[(j + 1) % n].x;
    lo = {std::min(lo.x, w[j].x), std::min(lo.y, w[j].y)};
    hi = {std::max(hi.x, w[j].x), std::max(hi.y, w[j].y)};
  }
  area = std::fabs(area) / 2;
  return area < kThin * std::hypot(hi.x - lo.x, hi.y - lo.y) ? 0 : area;
}
} // namespace

int Settle(Piece& p) {
  // the tip of a round thing leaves triangles with two corners in one place
  for (Buffer& b : p.surf) {
    size_t kept = 0;
    const auto same = [&](uint32_t i, uint32_t j) { return b.pos[i * size_t{3}] == b.pos[j * size_t{3}] && b.pos[i * size_t{3} + 1] == b.pos[j * size_t{3} + 1] && b.pos[i * size_t{3} + 2] == b.pos[j * size_t{3} + 2]; };
    for (size_t t = 0; t + 2 < b.idx.size(); t += 3) {
      const uint32_t v[3] = {b.idx[t], b.idx[t + 1], b.idx[t + 2]};
      if (same(v[0], v[1]) || same(v[1], v[2]) || same(v[2], v[0])) continue;
      for (const uint32_t k : v) b.idx[kept++] = k;
    }
    b.idx.resize(kept);
  }
  // measured from the middle: 300 m from the start the numbers are too coarse for this
  double mid[3] = {0, 0, 0}, corners = 0;
  for (const Buffer& b : p.surf) for (size_t k = 0; k < b.Verts(); k += 7, ++corners) for (size_t c = 0; c < 3; ++c) mid[c] += static_cast<double>(b.pos[k * 3 + c]);
  if (corners < 1) return 0;
  for (double& m : mid) m = std::round(m / corners);

  std::vector<Flat> all;
  std::vector<Key> order;
  std::vector<uint32_t> tri; // triangles (their first place in idx), those of a face together
  std::vector<uint32_t> up, first, own, of;
  size_t whole = 0;
  for (const Buffer& b : p.surf) whole += b.idx.size() / 3;
  tri.reserve(whole);
  all.reserve(whole / 2);
  order.reserve(whole / 2);
  for (int s = 0; s < kSurfaces; ++s) {
    const Buffer& b = p.surf[static_cast<size_t>(s)];
    const size_t verts = b.Verts(), tris = b.idx.size() / 3;
    if (!tris) continue;
    up.resize(verts);
    std::iota(up.begin(), up.end(), 0u);
    const auto Top = [&](uint32_t k) { while (up[k] != k) k = up[k] = up[up[k]]; return k; };
    for (size_t t = 0; t < tris; ++t) for (size_t c = 1; c < 3; ++c) up[Top(b.idx[t * 3 + c])] = Top(b.idx[t * 3]);
    // sorted by the face they belong to
    first.assign(verts + 1, 0);
    of.resize(tris);
    for (size_t t = 0; t < tris; ++t) ++first[(of[t] = Top(b.idx[t * 3])) + 1];
    for (size_t k = 0; k < verts; ++k) first[k + 1] += first[k];
    own = first;
    const size_t base = tri.size();
    tri.resize(base + tris);
    for (size_t t = 0; t < tris; ++t) tri[base + own[of[t]]++] = static_cast<uint32_t>(t * 3);
    for (size_t k = 0; k < verts; ++k) {
      if (first[k + 1] == first[k]) continue;
      Flat f;
      f.buffer = static_cast<uint32_t>(s);
      f.tri = static_cast<uint32_t>(base) + first[k];
      f.tris = first[k + 1] - first[k];
      const size_t v0 = b.idx[tri[f.tri]] * size_t{3}, v1 = b.idx[tri[f.tri] + 1] * size_t{3}, v2 = b.idx[tri[f.tri] + 2] * size_t{3};
      bool flat = true; // most of what is round is known by its first triangle
      for (size_t c = 0; c < 3; ++c) { const float n = b.nrm[v0 + c]; flat = flat && std::fabs(b.nrm[v1 + c] - n) < 1e-4f && std::fabs(b.nrm[v2 + c] - n) < 1e-4f; f.n[c] = static_cast<double>(n); }
      for (uint32_t t = f.tri; t < f.tri + f.tris && flat; ++t) {
        double q[3][3], g[3];
        for (size_t j = 0; j < 3; ++j) {
          const size_t v = b.idx[tri[t] + j];
          for (size_t c = 0; c < 3; ++c) { q[j][c] = static_cast<double>(b.pos[v * 3 + c]) - mid[c]; flat = flat && std::fabs(static_cast<double>(b.nrm[v * 3 + c]) - f.n[c]) < 1e-4; }
        }
        for (size_t c = 0; c < 3; ++c) { const size_t i = (c + 1) % 3, j = (c + 2) % 3; g[c] = (q[1][i] - q[0][i]) * (q[2][j] - q[0][j]) - (q[1][j] - q[0][j]) * (q[2][i] - q[0][i]); }
        const double l = std::sqrt(g[0] * g[0] + g[1] * g[1] + g[2] * g[2]), out = std::fabs(g[0] * f.n[0] + g[1] * f.n[1] + g[2] * f.n[2]);
        flat = flat && (l < 1e-5 || out > .9999 * l);
        f.area += l / 2;
        if (t == f.tri) f.d = f.n[0] * q[0][0] + f.n[1] * q[0][1] + f.n[2] * q[0][2];
      }
      if (!flat || f.area < kCovers) continue;
      uint64_t way = 0;
      for (size_t c = 0; c < 3; ++c) way = way << 11 | static_cast<uint64_t>(static_cast<int>(f.n[c] * 400 + 1024.5) - 512);
      f.now = f.d;
      order.push_back({way, static_cast<float>(f.d), static_cast<uint32_t>(all.size())});
      all.push_back(f);
    }
  }

  // those in one plane, or nearly
  std::sort(order.begin(), order.end(), [](const Key& i, const Key& j) { return i.way != j.way ? i.way < j.way : i.d != j.d ? i.d < j.d : i.face < j.face; });
  std::vector<uint32_t> plane, by;
  std::vector<Tri> one, other;
  std::vector<std::pair<uint32_t, uint32_t>> touch;
  int moved = 0;
  for (size_t i = 0; i < order.size();) {
    size_t e = i + 1;
    while (e < order.size() && order[e].way == order[i].way && order[e].d - order[e - 1].d < static_cast<float>(kNear)) ++e;
    if (e - i > 1) {
      plane.clear();
      for (size_t k = i; k < e; ++k) plane.push_back(order[k].face);
      const double* n = all[plane[0]].n;
      const bool lying = std::fabs(n[1]) > .9;
      double u[3] = {lying ? 1. : -n[2], 0, lying ? 0. : n[0]};
      const double l = std::sqrt(u[0] * u[0] + u[2] * u[2]);
      u[0] /= l; u[2] /= l;
      const double v[3] = {n[1] * u[2] - n[2] * u[1], n[2] * u[0] - n[0] * u[2], n[0] * u[1] - n[1] * u[0]};
      const auto at = [&](const Buffer& b, uint32_t corner) {
        const size_t w = corner * size_t{3};
        const double q[3] = {b.pos[w] - mid[0], b.pos[w + 1] - mid[1], b.pos[w + 2] - mid[2]};
        return P2f{q[0] * u[0] + q[1] * u[1] + q[2] * u[2], q[0] * v[0] + q[1] * v[1] + q[2] * v[2]};
      };
      for (const uint32_t k : plane) {
        Flat& f = all[k];
        const Buffer& b = p.surf[f.buffer];
        for (uint32_t t = f.tri; t < f.tri + f.tris; ++t) for (uint32_t j = 0; j < 3; ++j) {
          const P2f q = at(b, b.idx[tri[t] + j]);
          f.lo[0] = std::min(f.lo[0], q.x); f.hi[0] = std::max(f.hi[0], q.x);
          f.lo[1] = std::min(f.lo[1], q.y); f.hi[1] = std::max(f.hi[1], q.y);
        }
      }
      // from left to right, each with those that begin before it ends
      by.resize(plane.size());
      std::iota(by.begin(), by.end(), 0u);
      std::sort(by.begin(), by.end(), [&](uint32_t a, uint32_t b) { const double x = all[plane[a]].lo[0], y = all[plane[b]].lo[0]; return x != y ? x < y : a < b; });
      touch.clear();
      const auto apart = [](const Flat& a, const Flat& b) { return a.hi[1] - b.lo[1] < 1e-3 || b.hi[1] - a.lo[1] < 1e-3 || a.hi[0] - b.lo[0] < 1e-3 || b.hi[0] - a.lo[0] < 1e-3; };
      for (size_t a = 0; a < by.size(); ++a) for (size_t b = a + 1; b < by.size() && all[plane[by[b]]].lo[0] < all[plane[by[a]]].hi[0]; ++b) {
        const Flat& f = all[plane[by[a]]], &g = all[plane[by[b]]];
        if (std::fabs(f.d - g.d) > kNear || apart(f, g) || (f.buffer == g.buffer && static_cast<int>(f.buffer) == static_cast<int>(Surface::Stain))) continue;
        // the triangles of each that reach the other; a sheet of water has thousands
        const auto reach = [&](const Flat& of2, const Flat& to, std::vector<Tri>& out) {
          out.clear();
          const Buffer& b2 = p.surf[of2.buffer];
          for (uint32_t t = of2.tri; t < of2.tri + of2.tris; ++t) {
            Tri q{{at(b2, b2.idx[tri[t]]), at(b2, b2.idx[tri[t] + 1]), at(b2, b2.idx[tri[t] + 2])}, {}, {}};
            q.lo = {std::min({q.q[0].x, q.q[1].x, q.q[2].x}), std::min({q.q[0].y, q.q[1].y, q.q[2].y})};
            q.hi = {std::max({q.q[0].x, q.q[1].x, q.q[2].x}), std::max({q.q[0].y, q.q[1].y, q.q[2].y})};
            if (q.hi.x > to.lo[0] && q.lo.x < to.hi[0] && q.hi.y > to.lo[1] && q.lo.y < to.hi[1]) out.push_back(q);
          }
        };
        reach(f, g, one);
        reach(g, f, other);
        const auto left = [](const Tri& a2, const Tri& b2) { return a2.lo.x < b2.lo.x; };
        double wide = 0;
        for (const Tri& t : other) wide = std::max(wide, t.hi.x - t.lo.x);
        std::sort(other.begin(), other.end(), left);
        double sum = 0;
        for (size_t s = 0; s < one.size() && sum < kCovers; ++s) {
          const Tri& x = one[s];
          Tri from = x;
          from.lo.x -= wide;
          for (auto y = std::lower_bound(other.begin(), other.end(), from, left); y != other.end() && y->lo.x < x.hi.x && sum < kCovers; ++y)
            if (y->hi.x > x.lo.x && y->hi.y > x.lo.y && y->lo.y < x.hi.y) sum += Common(x.q, y->q);
        }
        if (sum >= kCovers) touch.push_back({by[a], by[b]});
      }
      if (!touch.empty()) {
        // the largest stays where it is; each smaller one goes before those it lies on
        std::vector<std::vector<uint32_t>> on(plane.size());
        for (const auto& t : touch) { on[t.first].push_back(t.second); on[t.second].push_back(t.first); }
        std::iota(by.begin(), by.end(), 0u);
        std::sort(by.begin(), by.end(), [&](uint32_t a, uint32_t b) { const int ra = Rank(all[plane[a]].buffer), rb = Rank(all[plane[b]].buffer); if (ra != rb) return ra < rb; const double x = all[plane[a]].area, y = all[plane[b]].area; return std::fabs(x - y) > 1e-6 * std::max(x, y) ? x > y : plane[a] < plane[b]; });
        std::vector<uint8_t> placed(plane.size(), 0);
        for (const uint32_t k : by) {
          Flat& f = all[plane[k]];
          for (bool again = true; again;) {
            again = false;
            for (const uint32_t o : on[k]) if (placed[o] && std::fabs(all[plane[o]].now - f.now) < .8 * kApart) { f.now = all[plane[o]].now + kApart; again = true; }
          }
          placed[k] = 1;
          if (f.now == f.d) continue;
          ++moved;
          Buffer& b = p.surf[f.buffer];
          // each corner once, though several triangles use it
          own.clear();
          for (uint32_t t = f.tri; t < f.tri + f.tris; ++t) for (size_t j = 0; j < 3; ++j) own.push_back(b.idx[tri[t] + j]);
          std::sort(own.begin(), own.end());
          own.erase(std::unique(own.begin(), own.end()), own.end());
          for (const uint32_t w : own) for (size_t c = 0; c < 3; ++c) b.pos[w * size_t{3} + c] = static_cast<float>(b.pos[w * size_t{3} + c] + f.n[c] * (f.now - f.d));
        }
      }
    }
    i = e;
  }
  return moved;
}

} // namespace mesh
} // namespace yr
