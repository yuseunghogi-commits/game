#include "Core/YRPlan.h"

#include <algorithm>
#include <cmath>

namespace yr {
namespace plan {

double Length(P2 a) { return std::sqrt(Dot(a, a)); }
P2 Unit(P2 a) { const double l = Length(a); return l > 0 ? a * (1 / l) : P2{1, 0}; }

double SegmentDistance(P2 p, P2 a, P2 b) {
  const P2 d = b - a;
  const double l2 = Dot(d, d), t = l2 > 0 ? std::min(1.0, std::max(0.0, Dot(p - a, d) / l2)) : 0;
  return Length(p - (a + d * t));
}

double SegmentsDistance(P2 a, P2 b, P2 c, P2 d) {
  const double p = Cross(b - a, c - a), q = Cross(b - a, d - a), r = Cross(d - c, a - c), s = Cross(d - c, b - c);
  if (p * q < 0 && r * s < 0) return 0;
  return std::min(std::min(SegmentDistance(a, c, d), SegmentDistance(b, c, d)), std::min(SegmentDistance(c, a, b), SegmentDistance(d, a, b)));
}

Poly Oblong(P2 m, double length, double width, double turn) {
  const P2 u = P2{std::cos(turn), std::sin(turn)} * (length / 2), v = Left(P2{std::cos(turn), std::sin(turn)}) * (width / 2);
  return {m - u - v, m + u - v, m + u + v, m - u + v};
}

Poly Strip(P2 a, P2 b, double width, double more) {
  const P2 u = Unit(b - a), v = Left(u) * (width / 2);
  a = a - u * more;
  b = b + u * more;
  return {a - v, b - v, b + v, a + v};
}

Poly Regular(P2 m, double inner, int sides, double turn) {
  Poly p;
  const double step = 2 * 3.14159265358979323846 / sides, r = inner / std::cos(step / 2);
  for (int k = 0; k < sides; ++k) p.push_back(m + P2{std::cos(turn + (k - 0.5) * step), std::sin(turn + (k - 0.5) * step)} * r);
  return p;
}

Poly Oval(P2 m, double length, double width, int sides, double turn) {
  Poly p;
  const double c = std::cos(turn), s = std::sin(turn), step = 2 * 3.14159265358979323846 / sides;
  for (int k = 0; k < sides; ++k) {
    const double u = length / 2 * std::cos((k + 0.5) * step), v = width / 2 * std::sin((k + 0.5) * step);
    p.push_back({m.x + c * u - s * v, m.z + s * u + c * v});
  }
  return p;
}

bool Inside(const Poly& p, P2 q, double margin) {
  for (size_t k = 0; k < p.size(); ++k) {
    const P2 a = p[k], e = p[(k + 1) % p.size()] - a;
    if (Cross(e, q - a) < -margin * Length(e)) return false;
  }
  return !p.empty();
}

double Area(const Poly& p) {
  double s = 0;
  for (size_t k = 0; k < p.size(); ++k) s += Cross(p[k], p[(k + 1) % p.size()]);
  return s / 2;
}

bool Meet(const Poly& a, const Poly& b, double margin) {
  // convex outlines are apart exactly when a side of one of them parts them
  for (const Poly* p : {&a, &b}) {
    const Poly& o = p == &a ? b : a;
    for (size_t k = 0; k < p->size(); ++k) {
      const P2 s = (*p)[k], e = Unit((*p)[(k + 1) % p->size()] - s);
      double most = -1e18;
      for (P2 q : o) most = std::max(most, Cross(e, q - s));
      if (most <= margin) return false;
    }
  }
  return true;
}

namespace {
/**
 * The part of a convex outline on one side of a line through a along e (unit): the left (keep > 0) or the
 * right. Each corner is judged once, and one as good as on the line counts as on it: outlines here share
 * lines all the time, and a corner judged twice can come out on either side (a compiler may round the two
 * differently), which loses it.
 */
Poly Cut(const Poly& p, P2 a, P2 e, int keep) {
  Poly out;
  std::vector<double> s(p.size());
  for (size_t k = 0; k < p.size(); ++k) { s[k] = keep * Cross(e, p[k] - a); if (std::abs(s[k]) < 1e-7) s[k] = 0; }
  for (size_t k = 0; k < p.size(); ++k) {
    const size_t o = (k + 1) % p.size();
    const P2 u = p[k], v = p[o];
    const double su = s[k], sv = s[o];
    if (su >= 0) out.push_back(u);
    if ((su > 0 && sv < 0) || (su < 0 && sv > 0)) out.push_back(u + (v - u) * (su / (su - sv)));
  }
  return out;
}
} // namespace
Plan::Bounds Plan::BoundsOf(const Poly& p) {
  Bounds b;
  for (P2 q : p) { b.x0 = std::min(b.x0, q.x); b.x1 = std::max(b.x1, q.x); b.z0 = std::min(b.z0, q.z); b.z1 = std::max(b.z1, q.z); }
  return b;
}
bool Plan::Apart(const Bounds& a, const Bounds& b) { return a.x1 < b.x0 || b.x1 < a.x0 || a.z1 < b.z0 || b.z1 < a.z0; }

Poly LeftOf(const Poly& p, P2 at, P2 dir) { return Cut(p, at, dir, 1); }

std::vector<Poly> Without(const Poly& a, const Poly& b) {
  if (!Meet(a, b, 1e-7)) return {a};
  std::vector<Poly> out;
  Poly rest = a;
  for (size_t k = 0; k < b.size(); ++k) {
    const P2 s = b[k], e = Unit(b[(k + 1) % b.size()] - s);
    Poly off = Cut(rest, s, e, -1);
    if (off.size() > 2 && Area(off) > 1e-6) out.push_back(std::move(off));
    rest = Cut(rest, s, e, 1);
    if (rest.size() < 3) break;
  }
  return out;
}

P2 FromFold(const Fold& f, P2 l) { const double c = std::cos(f.turn), s = std::sin(f.turn); return {f.x + c * l.x - s * l.z, f.z + s * l.x + c * l.z}; }
P2 ToFold(const Fold& f, P2 q) { const double c = std::cos(f.turn), s = std::sin(f.turn), x = q.x - f.x, z = q.z - f.z; return {c * x + s * z, -s * x + c * z}; }

std::vector<Poly> FoldShapes(const Fold& f) {
  const double w = kFoldWidth, h = kFoldTurn + w / 2;
  auto box = [&](double u0, double v0, double u1, double v1) { return Poly{FromFold(f, {u0, v0}), FromFold(f, {u1, v0}), FromFold(f, {u1, v1}), FromFold(f, {u0, v1})}; };
  return {box(-kFoldMouth, -kFoldPitch - w / 2, h, -kFoldPitch + w / 2), box(-h, -w / 2, h, w / 2), box(-h, kFoldPitch - w / 2, kFoldMouth, kFoldPitch + w / 2),
          box(kFoldTurn - w / 2, -kFoldPitch, h, 0), box(-h, 0, -kFoldTurn + w / 2, kFoldPitch)};
}

P2 Facing(double yaw) { return {-std::sin(yaw), -std::cos(yaw)}; }
double YawOf(P2 d) { return std::atan2(-d.x, -d.z); }

int Plan::Add(Shape s) {
  shapes.push_back(std::move(s));
  return static_cast<int>(shapes.size()) - 1;
}

int Plan::CellAt(double x, double z) const {
  const int i = static_cast<int>(std::floor(x / kCell)) + 1, j = static_cast<int>(std::floor(z / kCell)) + 1;
  return i < 0 || j < 0 || i >= nx_ || j >= nz_ ? -1 : j * nx_ + i;
}

namespace {
/** Every cell a box touches. */
template <class Fn> void Cells(double x0, double z0, double x1, double z1, double cell, int nx, int nz, Fn fn) {
  const int i0 = std::max(0, static_cast<int>(std::floor(x0 / cell)) + 1), i1 = std::min(nx - 1, static_cast<int>(std::floor(x1 / cell)) + 1);
  const int j0 = std::max(0, static_cast<int>(std::floor(z0 / cell)) + 1), j1 = std::min(nz - 1, static_cast<int>(std::floor(z1 / cell)) + 1);
  for (int j = j0; j <= j1; ++j) for (int i = i0; i <= i1; ++i) fn(j * nx + i);
}
} // namespace

void Plan::Finish() {
  nx_ = static_cast<int>(std::ceil(w / kCell)) + 2;
  nz_ = static_cast<int>(std::ceil(d / kCell)) + 2;
  // Most of it is often as it was the last time: only the walls near what has changed are worked out again.
  std::vector<uint8_t> again;
  bool same = cells_.size() == static_cast<size_t>(nx_) * nz_ && first_.size() == bounds_.size() + 1 && bounds_.size() <= shapes.size() && !bounds_.empty();
  for (size_t k = 0; same && k < bounds_.size(); ++k) {
    const Bounds b = BoundsOf(shapes[k].p);
    same = b.x0 == bounds_[k].x0 && b.x1 == bounds_[k].x1 && b.z0 == bounds_[k].z0 && b.z1 == bounds_[k].z1;
  }
  const size_t old = same ? bounds_.size() : 0;
  if (!same) cells_.assign(static_cast<size_t>(nx_) * nz_, {});
  bounds_.resize(shapes.size());
  for (size_t k = old; k < shapes.size(); ++k) {
    const Bounds b = bounds_[k] = BoundsOf(shapes[k].p);
    Cells(b.x0, b.z0, b.x1, b.z1, kCell, nx_, nz_, [&](int c) { cells_[static_cast<size_t>(c)].push_back(static_cast<int>(k)); });
  }
  high_.resize(shapes.size(), 0);
  if (same) {
    again.assign(shapes.size(), 0);
    std::vector<int> near;
    for (size_t k = 0; k < shapes.size(); ++k) {
      if (k < old && high_[k] == (shapes[k].solid ? 0 : shapes[k].height)) continue;
      const Bounds& b = bounds_[k];
      Near(b.x0 - .02, b.z0 - .02, b.x1 + .02, b.z1 + .02, near);
      again[k] = 1;
      for (int o : near) again[static_cast<size_t>(o)] = 1;
    }
  }
  for (size_t k = 0; k < shapes.size(); ++k) high_[k] = shapes[k].solid ? 0 : shapes[k].height;
  Walls(again);
}

int Plan::TopAt(P2 q) const {
  const int c = CellAt(q.x, q.z);
  if (c < 0) return -1;
  const std::vector<int>& in = cells_[static_cast<size_t>(c)];
  constexpr double kSlack = 1e-9;
  for (size_t k = in.size(); k-- > 0;) {
    const Bounds& b = bounds_[static_cast<size_t>(in[k])];
    if (q.x < b.x0 - kSlack || q.x > b.x1 + kSlack || q.z < b.z0 - kSlack || q.z > b.z1 + kSlack) continue;
    if (Inside(shapes[static_cast<size_t>(in[k])].p, q)) return in[k];
  }
  return -1;
}

void Plan::Near(double x0, double z0, double x1, double z1, std::vector<int>& out) const {
  out.clear();
  Cells(x0, z0, x1, z1, kCell, nx_, nz_, [&](int c) { const std::vector<int>& in = cells_[static_cast<size_t>(c)]; out.insert(out.end(), in.begin(), in.end()); });
  std::sort(out.begin(), out.end());
  out.erase(std::unique(out.begin(), out.end()), out.end());
}

std::vector<Poly> Plan::Showing(int shape) const {
  std::vector<Poly> parts{shapes[static_cast<size_t>(shape)].p};
  const Bounds b = BoundsOf(parts[0]);
  std::vector<int> near;
  Near(b.x0, b.z0, b.x1, b.z1, near);
  for (int k : near) {
    if (k <= shape || Apart(b, BoundsOf(shapes[static_cast<size_t>(k)].p))) continue;
    std::vector<Poly> next;
    for (const Poly& p : parts) for (Poly& q : Without(p, shapes[static_cast<size_t>(k)].p)) next.push_back(std::move(q));
    parts = std::move(next);
  }
  return parts;
}

void Plan::Walls(const std::vector<uint8_t>& again) {
  // Where two parts of the map meet, the line between them is a side of the later shape. So each side of each
  // shape is split wherever another shape's side crosses it, and a piece is a wall when this shape is the later
  // of the two found just left and just right of it and their ceilings (none: solid) differ.
  const std::vector<Side> had = std::move(sides);
  const std::vector<size_t> was = std::move(first_);
  sides.clear();
  sides.reserve(had.size());
  first_.assign(shapes.size() + 1, 0);
  std::vector<int> near;
  std::vector<double> at;
  constexpr double kOff = 1e-3;
  auto high = [&](int k) { return k >= 0 ? high_[static_cast<size_t>(k)] : 0.0; };
  for (size_t s = 0; s < shapes.size(); ++s) {
    first_[s] = sides.size();
    if (!again.empty() && !again[s]) {
      sides.insert(sides.end(), had.begin() + static_cast<std::ptrdiff_t>(was[s]), had.begin() + static_cast<std::ptrdiff_t>(was[s + 1]));
      continue;
    }
    const Poly& p = shapes[s].p;
    const Bounds& b = bounds_[s];
    Near(b.x0 - 0.01, b.z0 - 0.01, b.x1 + 0.01, b.z1 + 0.01, near);
    for (size_t k = 0; k < p.size(); ++k) {
      const P2 a = p[k], e = p[(k + 1) % p.size()] - a, u = Unit(e), n = Left(u);
      const double l = Length(e);
      if (l < 1e-6) continue;
      at.assign({0, l});
      for (int o : near) {
        if (o == static_cast<int>(s)) continue;
        const Poly& q = shapes[static_cast<size_t>(o)].p;
        for (size_t j = 0; j < q.size(); ++j) {
          const P2 c = q[j] - a, f = q[(j + 1) % q.size()] - a;
          const double hc = Dot(c, n), hf = Dot(f, n), tc = Dot(c, u), tf = Dot(f, u);
          if (std::abs(hc) < 1e-6) { if (tc > 0 && tc < l) at.push_back(tc); }
          else if ((hc < 0) != (hf < 0) && std::abs(hf) >= 1e-6) { const double t = tc + (tf - tc) * hc / (hc - hf); if (t > 0 && t < l) at.push_back(t); }
        }
      }
      std::sort(at.begin(), at.end());
      size_t from = sides.size();
      double begun = 0;
      for (size_t j = 0; j + 1 < at.size(); ++j) {
        if (at[j + 1] - at[j] < 1e-6) continue;
        const P2 m = a + u * ((at[j] + at[j + 1]) / 2);
        const int in = TopAt(m + n * kOff), out = TopAt(m - n * kOff);
        if (std::max(in, out) != static_cast<int>(s)) continue;
        const double hi = high(in), ho = high(out);
        if (std::abs(hi - ho) < 1e-6) continue;
        Side w1;
        w1.a = a + u * at[j];
        w1.b = a + u * at[j + 1];
        w1.n = n;
        w1.y0 = std::min(hi, ho);
        w1.y1 = std::max(hi, ho);
        w1.shape = hi > ho ? in : out;
        if (hi < ho) { std::swap(w1.a, w1.b); w1.n = n * -1; }
        // go on with the piece before it when nothing changed
        if (sides.size() > from) {
          Side& last = sides.back();
          if (std::abs(begun - at[j]) < 1e-6 && last.shape == w1.shape && std::abs(last.y0 - w1.y0) < 1e-6 && std::abs(last.y1 - w1.y1) < 1e-6 && Dot(last.n, w1.n) > 0) {
            if (hi < ho) last.a = w1.a; else last.b = w1.b;
            begun = at[j + 1];
            continue;
          }
        }
        sides.push_back(w1);
        begun = at[j + 1];
      }
    }
  }
  first_[shapes.size()] = sides.size();
  sideCells_.assign(cells_.size(), {});
  for (size_t k = 0; k < sides.size(); ++k) {
    const Side& s = sides[k];
    if (s.y0 > 0) continue; // only what stands on the floor is in the way
    Cells(std::min(s.a.x, s.b.x), std::min(s.a.z, s.b.z), std::max(s.a.x, s.b.x), std::max(s.a.z, s.b.z), kCell, nx_, nz_,
          [&](int c) { sideCells_[static_cast<size_t>(c)].push_back(static_cast<int>(k)); });
  }
}

double Plan::Ray(P2 from, P2 dir, double most) const {
  // cell by cell along the ray
  int i = static_cast<int>(std::floor(from.x / kCell)) + 1, j = static_cast<int>(std::floor(from.z / kCell)) + 1;
  const int di = dir.x > 0 ? 1 : -1, dj = dir.z > 0 ? 1 : -1;
  const double sx = std::abs(dir.x) > 1e-12 ? kCell / std::abs(dir.x) : 1e18, sz = std::abs(dir.z) > 1e-12 ? kCell / std::abs(dir.z) : 1e18;
  double tx = sx < 1e17 ? ((i - 1 + (di > 0)) * kCell - from.x) / dir.x : 1e18, tz = sz < 1e17 ? ((j - 1 + (dj > 0)) * kCell - from.z) / dir.z : 1e18;
  double best = most;
  for (double t = 0; t <= best;) {
    if (i < 0 || j < 0 || i >= nx_ || j >= nz_) break;
    for (int k : sideCells_[static_cast<size_t>(j) * nx_ + i]) {
      const Side& s = sides[static_cast<size_t>(k)];
      const double facing = Dot(dir, s.n);
      if (facing >= 0) continue; // leaving its solid: only possible from inside it
      const double hit = Dot(s.a - from, s.n) / facing;
      if (hit < 0 || hit >= best) continue;
      const P2 q = from + dir * hit, e = s.b - s.a;
      const double along = Dot(q - s.a, e);
      if (along >= -1e-7 && along <= Dot(e, e) + 1e-7) best = hit;
    }
    if (tx < tz) { t = tx; tx += sx; i += di; } else { t = tz; tz += sz; j += dj; }
  }
  return best;
}

bool Plan::Sees(P2 a, P2 b) const {
  const double l = Length(b - a);
  return l < 1e-6 || Ray(a, Unit(b - a), l) >= l - 1e-6;
}

double Plan::Clear(P2 q, double most) const {
  double best = most;
  Cells(q.x - most, q.z - most, q.x + most, q.z + most, kCell, nx_, nz_,
        [&](int c) { for (int k : sideCells_[static_cast<size_t>(c)]) best = std::min(best, SegmentDistance(q, sides[static_cast<size_t>(k)].a, sides[static_cast<size_t>(k)].b)); });
  return best;
}

void Plan::Group() {
  cols = std::max(1, static_cast<int>(std::ceil(w / kChunk)));
  rows = std::max(1, static_cast<int>(std::ceil(d / kChunk)));
  chunks.assign(static_cast<size_t>(cols) * rows, {});
  chunkOf_.assign(shapes.size(), 0);
  for (size_t k = 0; k < shapes.size(); ++k) {
    const Bounds b = BoundsOf(shapes[k].p);
    const int i = std::min(cols - 1, std::max(0, static_cast<int>((b.x0 + b.x1) / 2 / kChunk))), j = std::min(rows - 1, std::max(0, static_cast<int>((b.z0 + b.z1) / 2 / kChunk)));
    chunkOf_[k] = j * cols + i;
    if (shapes[k].solid) continue;
    Chunk& c = chunks[static_cast<size_t>(chunkOf_[k])];
    c.shapes.push_back(static_cast<int>(k));
    c.x0 = std::min(c.x0, b.x0); c.x1 = std::max(c.x1, b.x1);
    c.z0 = std::min(c.z0, b.z0); c.z1 = std::max(c.z1, b.z1);
  }
  for (size_t k = 0; k < sides.size(); ++k) chunks[static_cast<size_t>(ChunkOf(sides[k].shape))].sides.push_back(static_cast<int>(k));
  for (size_t k = 0; k < lamps.size(); ++k) chunks[static_cast<size_t>(ChunkOf(lamps[k].shape))].lamps.push_back(static_cast<int>(k));
  for (size_t k = 0; k < props.size(); ++k) chunks[static_cast<size_t>(ChunkOf(props[k].shape))].props.push_back(static_cast<int>(k));
}

std::vector<int> Plan::Around(P2 q, double near, double far) const {
  std::vector<uint8_t> want(chunks.size(), 0);
  for (size_t k = 0; k < chunks.size(); ++k) {
    const Chunk& c = chunks[k];
    if (c.Empty()) continue;
    const double dx = std::max(0.0, std::max(c.x0 - q.x, q.x - c.x1)), dz = std::max(0.0, std::max(c.z0 - q.z, q.z - c.z1));
    if (dx * dx + dz * dz < near * near) want[k] = 1;
  }
  constexpr int kRays = 120;
  for (int r = 0; r < kRays; ++r) {
    const double an = 2 * 3.14159265358979323846 * r / kRays;
    const P2 dir{std::cos(an), std::sin(an)};
    const double to = Ray(q, dir, far);
    for (double t = near * 0.5; t < to; t += 1.0) {
      const int k = FloorAt(q + dir * t);
      if (k >= 0) want[static_cast<size_t>(ChunkOf(k))] = 1;
    }
  }
  std::vector<int> out;
  for (size_t k = 0; k < want.size(); ++k) if (want[k]) out.push_back(static_cast<int>(k));
  return out;
}

int Plan::CrossFold(P2 a, Pose& b) const {
  const P2 to{b.x, b.z};
  for (size_t k = 0; k < folds.size(); ++k) {
    const Fold& f = folds[k];
    if (f.to < 0 || Length(P2{f.x, f.z} - to) > 6) continue;
    const P2 u = ToFold(f, a), v = ToFold(f, to);
    if ((u.x < 0) == (v.x < 0) || std::abs(v.z) > kFoldWidth / 2 || std::abs(u.z) > kFoldWidth / 2 || std::abs(v.x - u.x) > 2) continue;
    const Fold& g = folds[static_cast<size_t>(f.to)];
    const P2 q = FromFold(g, v), look = ToFold(f, P2{f.x, f.z} + Facing(b.yaw));
    b.x = q.x;
    b.z = q.z;
    b.yaw = YawOf(FromFold(g, look) - P2{g.x, g.z});
    return static_cast<int>(k);
  }
  return -1;
}

} // namespace plan
} // namespace yr
