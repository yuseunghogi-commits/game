// Faces that lie in the same place and look the same way: on the screen they would flicker, now one and now the other.
#pragma once

#include "Mesh/YRRegionMesh.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace doubled {

struct Place { double area = 0, x = 0, y = 0, z = 0; }; // m2 in all, and where the largest is
/** A triangle, in its plane. */
struct Face {
  double q[3][2], lo[2], hi[2], d, at[3];
  double up[3]; // how far each corner is along the direction the plane's faces look
  int s;      // its surface
  size_t tri; // its first place in that one's idx
};

/** Every pair of them: fn(face, face, m2, the middle of what they share, in their plane). Stains and glass are laid over others on purpose, and drawn as such. */
template <class Fn> void Each(const yr::mesh::Piece& p, double apart, Fn fn) {
  using yr::mesh::Surface;
  std::unordered_map<uint64_t, std::vector<Face>> planes;
  const auto key = [](long a, long b, long c, long d) { uint64_t h = 1469598103934665603ull; for (const long v : {a, b, c, d}) { h = (h ^ static_cast<uint64_t>(v)) * 1099511628211ull; h ^= h >> 31; } return h; };
  // Measured from the middle of the piece, and with the normals it was given: a normal worked out from the corners
  // of a small face, 300 m from the start, is off by more than what is looked for here.
  double mid[3] = {0, 0, 0}, all = 0;
  for (const yr::mesh::Buffer& b : p.surf) for (size_t k = 0; k < b.Verts(); ++k, ++all) for (size_t c = 0; c < 3; ++c) mid[c] += static_cast<double>(b.pos[k * 3 + c]);
  for (double& m : mid) m = std::round(m / std::max(1.0, all));
  for (int s = 0; s < yr::mesh::kSurfaces; ++s) {
    if (s == static_cast<int>(Surface::Stain) || s == static_cast<int>(Surface::Glass)) continue;
    const yr::mesh::Buffer& b = p.surf[static_cast<size_t>(s)];
    for (size_t t = 0; t + 2 < b.idx.size(); t += 3) {
      double a[3][3], n[3];
      bool even = true; // round things have other normals at every corner, and lie in no plane
      for (size_t c = 0; c < 3; ++c) n[c] = static_cast<double>(b.nrm[b.idx[t] * 3 + c]);
      for (size_t k = 0; k < 3; ++k) for (size_t c = 0; c < 3; ++c) {
        a[k][c] = static_cast<double>(b.pos[b.idx[t + k] * 3 + c]) - mid[c];
        even = even && std::fabs(static_cast<double>(b.nrm[b.idx[t + k] * 3 + c]) - n[c]) < 1e-4;
      }
      if (!even) continue;
      const double e[3] = {a[1][0] - a[0][0], a[1][1] - a[0][1], a[1][2] - a[0][2]}, f[3] = {a[2][0] - a[0][0], a[2][1] - a[0][1], a[2][2] - a[0][2]};
      const double g[3] = {e[1] * f[2] - e[2] * f[1], e[2] * f[0] - e[0] * f[2], e[0] * f[1] - e[1] * f[0]}, l = std::sqrt(g[0] * g[0] + g[1] * g[1] + g[2] * g[2]);
      if (l < 1e-5 || std::fabs(g[0] * n[0] + g[1] * n[1] + g[2] * n[2]) < .9999 * l) continue; // too small, or not across its normal
      long r[3];
      for (size_t c = 0; c < 3; ++c) r[c] = std::lround(n[c] * 400);
      const double m[3] = {static_cast<double>(r[0]) / 400, static_cast<double>(r[1]) / 400, static_cast<double>(r[2]) / 400}, k = std::sqrt(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);
      Face o;
      o.s = s;
      o.tri = t;
      o.d = n[0] * a[0][0] + n[1] * a[0][1] + n[2] * a[0][2];
      // two directions in the plane, the same for all that lie in it
      const bool flat = std::fabs(m[1]) > .9 * k;
      double u[3] = {flat ? 1. : -m[2], 0, flat ? 0. : m[0]};
      const double ul = std::sqrt(u[0] * u[0] + u[2] * u[2]);
      u[0] /= ul; u[2] /= ul;
      const double v[3] = {(m[1] * u[2] - m[2] * u[1]) / k, (m[2] * u[0] - m[0] * u[2]) / k, (m[0] * u[1] - m[1] * u[0]) / k};
      for (int c = 0; c < 2; ++c) { o.lo[c] = 1e18; o.hi[c] = -1e18; }
      for (int j = 0; j < 3; ++j) {
        o.q[j][0] = a[j][0] * u[0] + a[j][1] * u[1] + a[j][2] * u[2];
        o.q[j][1] = a[j][0] * v[0] + a[j][1] * v[1] + a[j][2] * v[2];
        o.up[j] = (a[j][0] * m[0] + a[j][1] * m[1] + a[j][2] * m[2]) / k;
        for (int c = 0; c < 2; ++c) { o.lo[c] = std::min(o.lo[c], o.q[j][c]); o.hi[c] = std::max(o.hi[c], o.q[j][c]); }
      }
      for (size_t c = 0; c < 3; ++c) o.at[c] = mid[c] + (a[0][c] + a[1][c] + a[2][c]) / 3;
      planes[key(r[0], r[1], r[2], std::lround(o.d * 100))].push_back(o);
    }
  }
  const auto overlap = [](const Face& a, const Face& b, double* mid2) { // of two triangles: one cut by the sides of the other
    double w[9][2], o[9][2];
    int n = 3;
    for (int k = 0; k < 3; ++k) for (int c = 0; c < 2; ++c) w[k][c] = a.q[k][c];
    const double turn = (b.q[1][0] - b.q[0][0]) * (b.q[2][1] - b.q[0][1]) - (b.q[1][1] - b.q[0][1]) * (b.q[2][0] - b.q[0][0]) < 0 ? -1 : 1;
    for (int k = 0; k < 3 && n; ++k) {
      const double *p0 = b.q[k], *p1 = b.q[(k + 1) % 3];
      const auto side = [&](const double* x) { return turn * ((p1[0] - p0[0]) * (x[1] - p0[1]) - (p1[1] - p0[1]) * (x[0] - p0[0])); };
      int m = 0;
      for (int j = 0; j < n; ++j) {
        const double *x = w[j], *y = w[(j + 1) % n], sx = side(x), sy = side(y);
        if (sx >= 0) { o[m][0] = x[0]; o[m++][1] = x[1]; }
        if ((sx >= 0) != (sy >= 0)) { const double t = sx / (sx - sy); o[m][0] = x[0] + (y[0] - x[0]) * t; o[m++][1] = x[1] + (y[1] - x[1]) * t; }
      }
      n = m;
      for (int j = 0; j < n; ++j) for (int c = 0; c < 2; ++c) w[j][c] = o[j][c];
    }
    double area = 0;
    mid2[0] = mid2[1] = 0;
    for (int j = 0; j < n; ++j) for (int c = 0; c < 2; ++c) mid2[c] += w[j][c] / n;
    for (int j = 0; j < n; ++j) area += w[j][0] * w[(j + 1) % n][1] - w[j][1] * w[(j + 1) % n][0];
    area = std::fabs(area) / 2;
    double from[2] = {1e18, 1e18}, to[2] = {-1e18, -1e18};
    for (int j = 0; j < n; ++j) for (int c = 0; c < 2; ++c) { from[c] = std::min(from[c], w[j][c]); to[c] = std::max(to[c], w[j][c]); }
    return n < 3 || area < .0002 * std::hypot(to[0] - from[0], to[1] - from[1]) ? 0 : area; // thinner than that is an edge where two meet at a slant
  };
  // Two that lean a little differently may be level where they are measured from, and well apart where they lie over one another.
  const auto height = [](const Face& f, const double* at) {
    const double ax = f.q[1][0] - f.q[0][0], ay = f.q[1][1] - f.q[0][1], bx = f.q[2][0] - f.q[0][0], by = f.q[2][1] - f.q[0][1], px = at[0] - f.q[0][0], py = at[1] - f.q[0][1], t = ax * by - ay * bx;
    const double u = (px * by - py * bx) / t, v = (ax * py - ay * px) / t;
    return f.up[0] * (1 - u - v) + f.up[1] * u + f.up[2] * v;
  };
  constexpr double kCell = .35;
  std::unordered_map<uint64_t, std::vector<size_t>> cells;
  for (const auto& plane : planes) {
    const std::vector<Face>& in = plane.second;
    if (in.size() < 2) continue;
    cells.clear();
    for (size_t k = 0; k < in.size(); ++k) {
      const Face& a = in[k];
      for (long i = static_cast<long>(std::floor(a.lo[0] / kCell)); static_cast<double>(i) * kCell < a.hi[0]; ++i) for (long j = static_cast<long>(std::floor(a.lo[1] / kCell)); static_cast<double>(j) * kCell < a.hi[1]; ++j) {
        std::vector<size_t>& here = cells[key(i, j, 0, 0)];
        for (const size_t o : here) {
          const Face& b = in[o];
          const double x = std::max(a.lo[0], b.lo[0]), y = std::max(a.lo[1], b.lo[1]);
          if (std::fabs(a.d - b.d) > .02 || x >= std::min(a.hi[0], b.hi[0]) || y >= std::min(a.hi[1], b.hi[1])) continue;
          if (static_cast<long>(std::floor(x / kCell)) != i || static_cast<long>(std::floor(y / kCell)) != j) continue; // counted in one cell only
          double shared[2];
          const double much = overlap(a, b, shared);
          if (much < 5e-6 || std::fabs(height(a, shared) - height(b, shared)) > apart) continue;
          fn(a, b, much, shared);
        }
        here.push_back(k);
      }
    }
  }
}
/** By pairs of surfaces. */
inline std::map<std::pair<int, int>, Place> Faces(const yr::mesh::Piece& p, double apart = 1.5e-4) {
  std::map<std::pair<int, int>, Place> found;
  Each(p, apart, [&](const Face& a, const Face& b, double much, const double*) {
    Place& at = found[{std::min(a.s, b.s), std::max(a.s, b.s)}];
    const double* q = (a.hi[0] - a.lo[0] + a.hi[1] - a.lo[1] < b.hi[0] - b.lo[0] + b.hi[1] - b.lo[1] ? a : b).at;
    at.area += much;
    if (at.area == much || much > at.area * .3) { at.x = q[0]; at.y = q[1]; at.z = q[2]; }
  });
  return found;
}
/** All of it, in m2. */
inline double Area(const yr::mesh::Piece& p) {
  double sum = 0;
  for (const auto& o : Faces(p)) sum += o.second.area;
  return sum;
}
/**
 * What two pieces that stand beside each other have in one place, in m2, and `where` the largest of it is: only what
 * looks different there, of another surface or with another picture or colour. Two that look alike may lie together.
 */
inline double Between(const yr::mesh::Piece& one, const yr::mesh::Piece& other, double* where = nullptr) {
  using yr::mesh::Buffer;
  const yr::mesh::Piece* of[2] = {&one, &other};
  double lo[3], hi[3];
  for (size_t c = 0; c < 3; ++c) { // only what lies in the boxes of both
    double from[2] = {1e18, 1e18}, to[2] = {-1e18, -1e18};
    for (int k = 0; k < 2; ++k) for (const Buffer& b : of[k]->surf) for (size_t i = c; i < b.pos.size(); i += 3) { const double v = static_cast<double>(b.pos[i]); from[k] = std::min(from[k], v); to[k] = std::max(to[k], v); }
    lo[c] = std::max(from[0], from[1]) - .002;
    hi[c] = std::min(to[0], to[1]) + .002;
    if (lo[c] > hi[c]) return 0;
  }
  yr::mesh::Piece both;
  for (const yr::mesh::Piece* p : of) for (size_t s = 0; s < p->surf.size(); ++s) {
    const Buffer& f = p->surf[s];
    Buffer& t = both.surf[s];
    for (size_t i = 0; i + 2 < f.idx.size(); i += 3) {
      bool in = true;
      for (size_t c = 0; c < 3 && in; ++c) {
        double a = 1e18, b = -1e18;
        for (size_t j = 0; j < 3; ++j) { const double v = static_cast<double>(f.pos[f.idx[i + j] * 3 + c]); a = std::min(a, v); b = std::max(b, v); }
        in = b > lo[c] && a < hi[c];
      }
      if (!in) continue;
      for (size_t j = 0; j < 3; ++j) {
        const size_t v = f.idx[i + j];
        for (size_t c = 0; c < 3; ++c) { t.pos.push_back(f.pos[v * 3 + c]); t.nrm.push_back(f.nrm[v * 3 + c]); }
        for (size_t c = 0; c < 2; ++c) t.uv0.push_back(f.uv0[v * 2 + c]);
        for (size_t c = 0; c < 4; ++c) t.col.push_back(f.col[v * 4 + c]);
        t.idx.push_back(static_cast<uint32_t>(t.idx.size()));
      }
    }
  }
  double sum = 0, most = 0;
  Each(both, 1.5e-4, [&](const Face& a, const Face& b, double much, const double* at) {
    if (a.s == b.s) {
      const Buffer& f = both.surf[static_cast<size_t>(a.s)];
      double seen[2][6];
      for (int k = 0; k < 2; ++k) {
        const Face& o = k ? b : a;
        const double ax = o.q[1][0] - o.q[0][0], ay = o.q[1][1] - o.q[0][1], bx = o.q[2][0] - o.q[0][0], by = o.q[2][1] - o.q[0][1], px = at[0] - o.q[0][0], py = at[1] - o.q[0][1], d = ax * by - ay * bx;
        const double u = (px * by - py * bx) / d, v = (ax * py - ay * px) / d;
        for (size_t c = 0; c < 6; ++c) {
          const auto there = [&](size_t j) { return static_cast<double>(c < 2 ? f.uv0[(o.tri + j) * 2 + c] : f.col[(o.tri + j) * 4 + c - 2]); };
          seen[k][c] = there(0) * (1 - u - v) + there(1) * u + there(2) * v;
        }
      }
      bool same = true;
      for (int c = 0; c < 6; ++c) { double d = seen[0][c] - seen[1][c]; if (c < 2) d -= std::round(d); same = same && std::fabs(d) < .012; }
      if (same) return;
    }
    sum += much;
    if (much > most) { most = much; if (where) for (int c = 0; c < 3; ++c) where[c] = a.at[c]; }
  });
  return sum;
}

/** A whole level in squares, `cols` in a row: what each has twice in itself, and with those round it. Says what is wrong; empty: nothing. */
inline std::string InSquares(int cols, int n, const std::function<const yr::mesh::Piece*(int)>& piece) {
  double in = 0, most = 0, among = 0, worst = 0, at[3] = {0, 0, 0};
  int where = -1, a = -1, b = -1;
  std::mutex keep;
  std::atomic<int> next{0};
  std::vector<std::thread> t;
  for (int w = 0; w < 4; ++w) t.emplace_back([&] {
    for (int k; (k = next++) < n;) {
      const double own = Area(*piece(k));
      { const std::lock_guard<std::mutex> hold(keep); in += own; if (own > most) { most = own; where = k; } }
      for (const auto& d : {std::pair<int, int>{1, 0}, {0, 1}, {1, 1}, {-1, 1}}) {
        const int i = k % cols + d.first, o = i + (k / cols + d.second) * cols;
        if (i < 0 || i >= cols || o >= n) continue;
        double q[3] = {0, 0, 0};
        const double shared = Between(*piece(k), *piece(o), q);
        const std::lock_guard<std::mutex> hold(keep);
        among += shared;
        if (shared > worst) { worst = shared; a = k; b = o; for (int c = 0; c < 3; ++c) at[c] = q[c]; }
      }
    }
  });
  for (std::thread& x : t) x.join();
  std::printf("    faces in one place: %.4f m2 within %d pieces, %.3f m2 between them\n", in, n, among);
  char say[200] = "";
  if (most > .02) std::snprintf(say, sizeof say, "%.4f m2 of piece %d lie in the place of something else", most, where);
  else if (worst > .25) std::snprintf(say, sizeof say, "%.3f m2 in one place between pieces %d and %d, near %.2f %.2f %.2f", worst, a, b, at[0], at[1], at[2]);
  return say;
}

} // namespace doubled
