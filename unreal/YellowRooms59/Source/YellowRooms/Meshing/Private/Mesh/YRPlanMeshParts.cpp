#include "YRPlanMeshParts.h"

namespace yr {
namespace mesh {
namespace parts {

using plan::P2;
using plan::Poly;

void Across(V3 d, V3& a, V3& b, double spin) {
  a = std::abs(d.y) > 0.9 ? V3{std::cos(spin), 0, std::sin(spin)} : Norm(Cross(d, V3{0, 1, 0}));
  b = Cross(a, d);
}
void Tube(Writer& w, V3 a, V3 b, double r0, double r1, int sides, double along, double spin) {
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
void Disc(Writer& w, V3 m, V3 n, double r, int sides, double spin) {
  V3 p, q;
  Across(n, p, q, spin);
  const auto At = [&](int k) { const double t = 2 * kPi * k / sides + kPi / sides; return Add(Add(m, p, r * std::cos(t)), q, r * std::sin(t)); };
  for (int k = 1; k + 1 < sides; k += 2) {
    const V3 c[4] = {At(0), At(k), At(k + 1), At(std::min(k + 2, sides - 1))};
    for (const V3& v : c) w.Push(v, n, Dot(Sub(v, m), p), Dot(Sub(v, m), q));
    w.Close(c[0], c[1], c[2], n);
  }
}
void Ball(Writer& w, V3 m, double r, int around, int up, double spin) {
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

Base Standing(double x, double z, double turn, double off) {
  Base b;
  b.o = {x, 0, z};
  b.x = {std::cos(turn), 0, std::sin(turn)};
  b.z = {-std::sin(turn), 0, std::cos(turn)};
  b.off = off;
  return b;
}
Base Hanging(P2 at, double y, P2 n, double off) {
  Base b;
  b.o = {at.x, y, at.z};
  b.x = {n.z, 0, -n.x};
  b.z = {n.x, 0, n.z};
  b.off = off;
  return b;
}

void Bar(Writer& w, const Base& b, double x0, double y0, double z0, double x1, double y1, double z1, bool up, int hidden) {
  const float one[4] = {1, 1, 1, 1};
  const auto face = [&](V3 p0, V3 p1, V3 p2, V3 p3, V3 n, double a0, double c0, double a1, double c1) { // a along x (or z), c up
    const V3 p[4] = {b.At(p0.x, p0.y, p0.z), b.At(p1.x, p1.y, p1.z), b.At(p2.x, p2.y, p2.z), b.At(p3.x, p3.y, p3.z)};
    const double o = b.off, q = b.off * 1.7;
    if (up) Face(w, p, b.Dir(n.x, n.y, n.z), {c0 + o, a0 + q, c0 + o, a1 + q, c1 + o, a1 + q, c1 + o, a0 + q}, one);
    else Face(w, p, b.Dir(n.x, n.y, n.z), {a0 + o, q - c0, a1 + o, q - c0, a1 + o, q - c1, a0 + o, q - c1}, one);
  };
  if (!(hidden & 1)) face({x0, y0, z0}, {x0, y0, z1}, {x0, y1, z1}, {x0, y1, z0}, {-1, 0, 0}, z0, y0, z1, y1);
  if (!(hidden & 2)) face({x1, y0, z0}, {x1, y0, z1}, {x1, y1, z1}, {x1, y1, z0}, {1, 0, 0}, z0, y0, z1, y1);
  if (!(hidden & 4)) face({x0, y0, z0}, {x1, y0, z0}, {x1, y0, z1}, {x0, y0, z1}, {0, -1, 0}, x0, z0, x1, z1);
  if (!(hidden & 8)) face({x0, y1, z0}, {x1, y1, z0}, {x1, y1, z1}, {x0, y1, z1}, {0, 1, 0}, x0, z0, x1, z1);
  if (!(hidden & 16)) face({x0, y0, z0}, {x1, y0, z0}, {x1, y1, z0}, {x0, y1, z0}, {0, 0, -1}, x0, y0, x1, y1);
  if (!(hidden & 32)) face({x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}, {0, 0, 1}, x0, y0, x1, y1);
}

void Soft(Writer& w, const Base& b, double x0, double y0, double z0, double x1, double y1, double z1, double r) {
  // corner k of level l: which way it lies (sx, sz), and the points on its two sides
  struct Pt { V3 p, n; };
  const auto put = [&](const Pt& p0, const Pt& p1, const Pt& p2, const Pt& p3) {
    V3 n{0, 0, 0};
    for (const Pt* q : {&p0, &p1, &p2, &p3}) {
      const V3 at = b.At(q->p.x, q->p.y, q->p.z), m = b.Dir(q->n.x, q->n.y, q->n.z);
      n = Add(n, m);
      const double u = std::abs(q->n.y) > .7 ? q->p.x : q->p.x + q->p.z, v = std::abs(q->n.y) > .7 ? q->p.z : -q->p.y;
      w.Push(at, m, u + b.off, v + b.off);
    }
    const V3 a = b.At(p0.p.x, p0.p.y, p0.p.z), c = b.At(p1.p.x, p1.p.y, p1.p.z), d = b.At(p2.p.x, p2.p.y, p2.p.z);
    w.Close(a, c, d, Norm(n));
  };
  const V3 left{-1, 0, 0}, right{1, 0, 0}, back{0, 0, -1}, front{0, 0, 1}, top{0, 1, 0};
  const double t = y1 - r;
  const auto side = [&](V3 a, V3 c, V3 n) { put({{a.x, y0, a.z}, n}, {{c.x, y0, c.z}, n}, {{c.x, t, c.z}, n}, {{a.x, t, a.z}, n}); };
  side({x0 + r, 0, z0}, {x1 - r, 0, z0}, back);
  side({x0 + r, 0, z1}, {x1 - r, 0, z1}, front);
  side({x0, 0, z0 + r}, {x0, 0, z1 - r}, left);
  side({x1, 0, z0 + r}, {x1, 0, z1 - r}, right);
  put({{x0 + r, y1, z0 + r}, top}, {{x1 - r, y1, z0 + r}, top}, {{x1 - r, y1, z1 - r}, top}, {{x0 + r, y1, z1 - r}, top});
  const auto edge = [&](V3 a, V3 c, V3 n, V3 in) { put({{a.x, t, a.z}, n}, {{c.x, t, c.z}, n}, {{c.x + in.x * r, y1, c.z + in.z * r}, top}, {{a.x + in.x * r, y1, a.z + in.z * r}, top}); };
  edge({x0 + r, 0, z0}, {x1 - r, 0, z0}, back, front);
  edge({x0 + r, 0, z1}, {x1 - r, 0, z1}, front, back);
  edge({x0, 0, z0 + r}, {x0, 0, z1 - r}, left, right);
  edge({x1, 0, z0 + r}, {x1, 0, z1 - r}, right, left);
  for (int k = 0; k < 4; ++k) {
    const bool a = k & 1, c = k & 2;
    const double x = a ? x1 : x0, z = c ? z1 : z0, ix = a ? -r : r, iz = c ? -r : r;
    const V3 nx = a ? right : left, nz = c ? front : back;
    put({{x + ix, y0, z}, nz}, {{x, y0, z + iz}, nx}, {{x, t, z + iz}, nx}, {{x + ix, t, z}, nz});
    put({{x + ix, t, z}, nz}, {{x, t, z + iz}, nx}, {{x + ix, y1, z + iz}, top}, {{x + ix, y1, z + iz}, top});
  }
}

void Lathe(Writer& w, const Base& b, const std::vector<Ring>& o, int sides) {
  const size_t n = o.size();
  std::vector<P2> own; // of each length of the outline: outwards, up
  for (size_t j = 0; j + 1 < n; ++j) own.push_back(plan::Unit(P2{o[j + 1].y - o[j].y, o[j].r - o[j + 1].r}));
  double along = b.off;
  for (size_t j = 0; j + 1 < n; ++j) {
    const auto Shared = [&](size_t i, size_t k) { return k < own.size() && plan::Dot(own[i], own[k]) > .55 ? plan::Unit(own[i] + own[k]) : own[i]; };
    const P2 m[2] = {j ? Shared(j, j - 1) : own[j], Shared(j, j + 1)};
    const double l = plan::Length(P2{o[j + 1].r - o[j].r, o[j + 1].y - o[j].y});
    for (int k = 0; k < sides; ++k) {
      V3 c[4], mid{0, 0, 0};
      for (int i = 0; i < 4; ++i) {
        const int q = k + (i == 1 || i == 2), e = i > 1;
        const Ring& g = o[j + static_cast<size_t>(e)];
        const double t = 2 * kPi * q / sides, r = g.r * (1 + (q & 1 ? -g.wave : g.wave));
        c[i] = b.At(r * std::cos(t), g.y, r * std::sin(t));
        const V3 v = b.Dir(m[e].x * std::cos(t), m[e].z, m[e].x * std::sin(t));
        mid = Add(mid, v);
        w.Push(c[i], v, q * 2 * kPi * std::max(o[j].r, o[j + 1].r) / sides, along + (e ? l : 0));
      }
      // the ring may shrink to a point at either end
      if (o[j].r > 1e-6) w.Close(c[0], c[1], c[2], Norm(mid)); else w.Close(c[0], c[2], c[3], Norm(mid));
    }
    along += l;
  }
}

void Sheet(Writer& w, const V3 (&p)[4]) {
  const V3 n = Norm(Cross(Sub(p[1], p[0]), Sub(p[2], p[0])));
  const V3 u = Norm(Sub(p[1], p[0]));
  for (double s : {1.0, -1.0}) {
    const V3 m{n.x * s, n.y * s, n.z * s};
    for (const V3& q : p) { const V3 d = Sub(q, p[0]); const double a = Dot(d, u); w.Push(q, m, a, std::sqrt(std::max(0.0, Dot(d, d) - a * a))); }
    w.Close(p[0], p[1], p[2], m);
  }
}

void Cell(Writer& w, V3 at, V3 u, V3 v, V3 n, int cell, int cols, int rows, double cu, double cv) {
  const V3 c[4] = {Add(Add(at, u, -1), v), Add(Add(at, u), v), Add(Add(at, u), v, -1), Add(Add(at, u, -1), v, -1)};
  w.Quad(c[0], c[1], c[2], c[3], n);
  float* uv = &w.b.uv0[(w.b.Verts() - 4) * 2];
  const double mu = cell % cols + .5, mv = cell / cols + .5, us[4] = {mu - cu / 2, mu + cu / 2, mu + cu / 2, mu - cu / 2}, vs[4] = {mv + cv / 2, mv + cv / 2, mv - cv / 2, mv - cv / 2};
  for (int i = 0; i < 4; ++i) { uv[i * 2] = static_cast<float>(us[i] / cols); uv[i * 2 + 1] = static_cast<float>(vs[i] / rows); }
}

int FoldAt(const plan::Plan& m, P2 q) {
  for (size_t k = 0; k < m.folds.size(); ++k) { const plan::Fold& f = m.folds[k]; if (std::abs(f.x - q.x) < 5 && std::abs(f.z - q.z) < 5) return static_cast<int>(k); }
  return -1;
}

void LayFlat(Piece& p, const plan::Plan& m, int shape, bool folded, const Coat& under, const Coat& over) {
  const plan::Shape& s = m.shapes[static_cast<size_t>(shape)];
  const P2 u = plan::Unit(s.p[1] - s.p[0]), v = plan::Left(u);
  const int fold = folded ? FoldAt(m, s.p[0]) : -1;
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
  std::vector<Poly> parts = m.Showing(shape);
  for (int k = 0; k < 2; ++k)
    for (double c : at[k]) {
      std::vector<Poly> next;
      const P2 on = (k ? v : u) * c, dir = k ? u : v * -1;
      for (const Poly& q : parts) for (const Poly& h : {plan::LeftOf(q, on, dir), plan::LeftOf(q, on, dir * -1)}) if (h.size() > 2 && plan::Area(h) > 1e-5) next.push_back(h);
      parts = std::move(next);
    }
  Writer floor = W(p, under.s), slab = W(p, over.s);
  Paint(floor, under.t);
  floor.a = under.a;
  Paint(slab, over.t);
  slab.a = over.a;
  for (const Poly& q : parts) {
    for (int e = 0; e < 2; ++e) {
      Writer& w = e ? slab : floor;
      const V3 n{0, e ? -1.0 : 1.0, 0};
      const double y = e ? s.height : 0;
      const uint32_t base = static_cast<uint32_t>(w.b.Verts());
      for (P2 c : q) { const P2 t = fold < 0 ? c : plan::ToFold(m.folds[static_cast<size_t>(fold)], c); w.Push({c.x, y, c.z}, n, t.x, t.z, Contact(m.Clear(c, .55))); }
      for (uint32_t k = 1; k + 1 < q.size(); ++k) {
        // an outline keeps its inside on the left with z up the page: seen from above that is clockwise in (x, y, z)
        const uint32_t i1 = base + k + (e ? 0 : 1), i2 = base + k + (e ? 1 : 0);
        w.b.idx.insert(w.b.idx.end(), {base, i1, i2});
      }
    }
  }
}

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

void WallSolid(ChunkBuild& out, const plan::Plan& m, const plan::Side& s) {
  if (s.y0 > 0) return;
  const P2 e = plan::Unit(s.b - s.a);
  const double l = plan::Length(s.b - s.a);
  // its collision reaches into the wall, but not out of the far side of a sharp corner
  constexpr double thick = .2, thin = .02;
  const auto Deep = [&](double t) { for (double d : {.05, .1, .15, .2}) if (m.HeightAt(s.a + e * t - s.n * d) > 0) return false; return true; };
  double t0 = 0, t1 = l;
  while (t0 < l && !Deep(std::min(l, t0 + .01))) t0 += .06;
  while (t1 > t0 && !Deep(std::max(0.0, t1 - .01))) t1 -= .06;
  const auto box = [&](double from_, double to, double deep) {
    if (to - from_ < 1e-4) return;
    const P2 c = s.a + e * ((from_ + to) / 2) - s.n * (deep / 2);
    out.solid.push_back({c.x, c.z, std::atan2(e.z, e.x), (to - from_) / 2, deep / 2, 0, s.y1});
  };
  t0 = std::min(t0, l);
  t1 = std::max(t1, t0);
  box(0, t0, thin);
  box(t0, t1, thick);
  box(t1, l, thin);
}

} // namespace parts
} // namespace mesh
} // namespace yr
