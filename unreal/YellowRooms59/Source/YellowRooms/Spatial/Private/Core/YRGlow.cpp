#include "Core/YRGlow.h"

#include <algorithm>
#include <cmath>

namespace yr {
namespace glow {

namespace {
constexpr double kPi = 3.14159265358979323846;
V3 Mul(V3 a, V3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
} // namespace

void Field::Add(const Upright& u, V3 tone) {
  Block b;
  b.p = plan::Oblong({u.x, u.z}, u.hx * 2, u.hz * 2, u.turn);
  b.y0 = u.y0;
  b.y1 = u.y1;
  b.tone = tone;
  blocks.push_back(b);
}
void Field::Add(const plan::Poly& p, double y0, double y1, V3 tone) {
  Block b;
  b.p = p;
  b.y0 = y0;
  b.y1 = y1;
  b.tone = tone;
  blocks.push_back(b);
}

/** Long walls at an angle have large boxes round them, which every ray near them has to look into: cut them up. */
void Field::Chop() {
  constexpr double kLong = 4.5;
  for (size_t k = 0; k < blocks.size(); ++k) {
    for (int guard = 0; guard < 12; ++guard) {
      Block& b = blocks[k];
      double x0 = 1e18, z0 = 1e18, x1 = -1e18, z1 = -1e18, best = 0;
      plan::P2 u{};
      for (size_t i = 0; i < b.p.size(); ++i) {
        const plan::P2 q = b.p[i], e = b.p[(i + 1) % b.p.size()] - q;
        x0 = std::min(x0, q.x); z0 = std::min(z0, q.z); x1 = std::max(x1, q.x); z1 = std::max(z1, q.z);
        if (plan::Length(e) > best) { best = plan::Length(e); u = plan::Unit(e); }
      }
      if (std::max(x1 - x0, z1 - z0) < kLong || std::min(x1 - x0, z1 - z0) < .4 || best < 2) break;
      double lo = 1e18, hi = -1e18;
      for (const plan::P2& q : b.p) { lo = std::min(lo, Dot(q, u)); hi = std::max(hi, Dot(q, u)); }
      const double mid = (lo + hi) / 2;
      plan::Poly low, high;
      for (size_t i = 0; i < b.p.size(); ++i) {
        const plan::P2 q = b.p[i], r = b.p[(i + 1) % b.p.size()];
        const double s = Dot(q, u) - mid, t = Dot(r, u) - mid;
        (s <= 0 ? low : high).push_back(q);
        if ((s <= 0) != (t <= 0)) { const plan::P2 m = q + (r - q) * (s / (s - t)); low.push_back(m); high.push_back(m); }
      }
      if (low.size() < 3 || high.size() < 3) break;
      Block other = b;
      other.p = high;
      b.p = low;
      blocks.push_back(other);
    }
  }
}

void Field::Finish() {
  Chop();
  std::vector<Box3> boxes;
  boxes.reserve(blocks.size());
  for (const Block& b : blocks) {
    Box3 o{{1e18, b.y0, 1e18}, {-1e18, b.y1, -1e18}};
    for (const plan::P2& q : b.p) { o.lo.x = std::min(o.lo.x, q.x); o.lo.z = std::min(o.lo.z, q.z); o.hi.x = std::max(o.hi.x, q.x); o.hi.z = std::max(o.hi.z, q.z); }
    boxes.push_back(drift::Grown(o, 1e-5));
  }
  tree_.Build(boxes);
  double x1 = -1e18, z1 = -1e18;
  x0_ = z0_ = 1e18;
  for (const Source& s : lamps) { x0_ = std::min(x0_, s.at.x - s.reach); z0_ = std::min(z0_, s.at.z - s.reach); x1 = std::max(x1, s.at.x + s.reach); z1 = std::max(z1, s.at.z + s.reach); }
  nx_ = nz_ = 0;
  if (lamps.empty()) return;
  nx_ = static_cast<int>((x1 - x0_) / kCell) + 1;
  nz_ = static_cast<int>((z1 - z0_) / kCell) + 1;
  first_.assign(static_cast<size_t>(nx_) * static_cast<size_t>(nz_) + 1, 0);
  const auto cells = [&](const Source& s, const std::function<void(size_t)>& fn) {
    const int i0 = static_cast<int>((s.at.x - s.reach - x0_) / kCell), i1 = std::min(nx_ - 1, static_cast<int>((s.at.x + s.reach - x0_) / kCell));
    const int j0 = static_cast<int>((s.at.z - s.reach - z0_) / kCell), j1 = std::min(nz_ - 1, static_cast<int>((s.at.z + s.reach - z0_) / kCell));
    for (int j = j0; j <= j1; ++j) for (int i = i0; i <= i1; ++i) fn(static_cast<size_t>(j) * static_cast<size_t>(nx_) + static_cast<size_t>(i));
  };
  for (const Source& s : lamps) cells(s, [&](size_t c) { ++first_[c + 1]; });
  for (size_t k = 1; k < first_.size(); ++k) first_[k] += first_[k - 1];
  items_.resize(static_cast<size_t>(first_.back()));
  std::vector<int> at(first_.begin(), first_.end() - 1);
  for (size_t k = 0; k < lamps.size(); ++k) cells(lamps[k], [&](size_t c) { items_[static_cast<size_t>(at[c]++)] = static_cast<int>(k); });
}

double Field::Meets(const Block& b, V3 o, V3 d, double far, V3* n) const {
  double t0 = 0, t1 = far;
  V3 in{};
  if (std::fabs(d.y) < 1e-12) { if (o.y < b.y0 || o.y > b.y1) return -1; }
  else {
    double a = (b.y0 - o.y) / d.y, c = (b.y1 - o.y) / d.y;
    if (a > c) std::swap(a, c);
    if (a > t0) { t0 = a; in = {0, d.y > 0 ? -1.0 : 1.0, 0}; }
    t1 = std::min(t1, c);
    if (t0 > t1) return -1;
  }
  const size_t count = b.p.size();
  for (size_t k = 0; k < count; ++k) {
    const plan::P2 a = b.p[k], e = b.p[(k + 1) % count] - a;
    // inside on the left: cross(e, q - a) >= 0
    const double from = e.x * (o.z - a.z) - e.z * (o.x - a.x), by = e.x * d.z - e.z * d.x;
    if (std::fabs(by) < 1e-12) { if (from < 0) return -1; continue; }
    const double t = -from / by;
    if (by > 0) { if (t > t0) { t0 = t; const double l = std::hypot(e.x, e.z); in = {e.z / l, 0, -e.x / l}; } }
    else t1 = std::min(t1, t);
    if (t0 > t1) return -1;
  }
  if (n) *n = in;
  return t0;
}

int Field::Ray(V3 o, V3 d, double* far, V3* n) const {
  int hit = -1;
  tree_.Along(o, d, far, [&](int k) {
    V3 m;
    const double t = Meets(blocks[static_cast<size_t>(k)], o, d, *far, &m);
    if (t >= 0 && t < *far) { *far = t; hit = k; if (n) *n = m; }
    return true;
  });
  return hit;
}

bool Field::Clear(V3 a, V3 b) const {
  const V3 e = b - a;
  double far = Length(e);
  if (far < 1e-6) return true;
  const V3 d = e * (1 / far);
  bool open = true;
  tree_.Along(a, d, &far, [&](int k) {
    const Block& o = blocks[static_cast<size_t>(k)];
    if (!o.clear && Meets(o, a, d, far, nullptr) >= 0) open = false;
    return open;
  });
  return open;
}

bool Field::Within(V3 p) const {
  bool in = false;
  tree_.Near({p, p}, [&](int k) {
    const Block& b = blocks[static_cast<size_t>(k)];
    in = !b.clear && p.y > b.y0 && p.y < b.y1 && plan::Inside(b.p, {p.x, p.z});
    return !in;
  });
  return in;
}

V3 Field::Direct(V3 p, V3 n) const {
  V3 sum{};
  const V3 from = p + n * .012;
  if (sun.x + sun.y + sun.z > 0) {
    const double c = Dot(n, sunFrom);
    if (c > 0 && Clear(from, from + sunFrom * 400)) sum = sum + sun * (c / kPi);
  }
  if (!nx_) return sum;
  const int i = static_cast<int>(std::floor((p.x - x0_) / kCell)), j = static_cast<int>(std::floor((p.z - z0_) / kCell));
  if (i < 0 || j < 0 || i >= nx_ || j >= nz_) return sum;
  const size_t cell = static_cast<size_t>(j) * static_cast<size_t>(nx_) + static_cast<size_t>(i);
  for (int k = first_[cell]; k < first_[cell + 1]; ++k) {
    const Source& s = lamps[static_cast<size_t>(items_[static_cast<size_t>(k)])];
    if (std::fabs(s.at.y - p.y) > s.reach) continue;
    const double size = Length(s.along);
    const int parts = size > .05 && Dot(s.at - from, s.at - from) < 30 * size * size ? 2 : 1;
    for (int q = 0; q < parts; ++q) {
      const V3 to = s.at + s.along * (parts == 1 ? 0.0 : q ? .55 : -.55) - from;
      const double d2 = Dot(to, to), l = std::sqrt(d2);
      if (l > s.reach || l < 1e-6) continue;
      const double c = Dot(n, to) / l;
      if (c <= 0) continue;
      const bool all = s.face.x == 0 && s.face.y == 0 && s.face.z == 0;
      const double way = all ? 1 : s.round + (1 - s.round) * std::max(0.0, -Dot(s.face, to) / l);
      const double edge = l / s.reach, fade = 1 - edge * edge * edge * edge;
      const double give = way * c * fade * fade / ((d2 + .02) * kPi * parts);
      if (give * (s.power.x + s.power.y + s.power.z) < faint) continue;
      if (!Clear(from, from + to)) continue;
      sum = sum + s.power * give;
    }
  }
  return sum;
}

V3 Field::Seen(V3 o, V3 d, double far, Lit* known) const {
  double t = far;
  V3 n;
  const int k = Ray(o, d, &t, &n);
  if (k < 0) return sky;
  const Block& b = blocks[static_cast<size_t>(k)];
  if (b.clear) return b.shine;
  const V3 p = o + d * t;
  if (!known) return b.shine + Mul(b.tone, Direct(p, n)) * again;
  // many rays end close to each other: the light is asked for once in every patch of a face
  const auto part = [](double v, double by) { return static_cast<uint64_t>(static_cast<int64_t>(std::floor(v * by)) & 0x3ffff); };
  const uint64_t way = static_cast<uint64_t>(std::lround((n.x + 1) * 7)) * 225 + static_cast<uint64_t>(std::lround((n.y + 1) * 7)) * 15 + static_cast<uint64_t>(std::lround((n.z + 1) * 7));
  const uint64_t key = ((part(p.x - n.x * .02, 1.3) * 0x40000 + part(p.z - n.z * .02, 1.3)) * 0x1000 + (part(p.y - n.y * .02, 1.6) & 0xfff)) ^ (way * 0x9e3779b97f4a7c15ull);
  const auto found = known->find(key);
  if (found != known->end()) return b.shine + Mul(b.tone, found->second) * again;
  const V3 lit = Direct(p, n);
  (*known)[key] = lit;
  return b.shine + Mul(b.tone, lit) * again;
}

// ---------------------------------------------------------------------------------------------------- the light in the air

const Probes::Probe& Probes::Get(int i, int j, int k) {
  const uint64_t key = (static_cast<uint64_t>(static_cast<uint32_t>(i + 4096)) << 40) ^ (static_cast<uint64_t>(static_cast<uint32_t>(j + 4096)) << 20) ^ static_cast<uint64_t>(static_cast<uint32_t>(k + 4096));
  const auto found = all_.find(key);
  if (found != all_.end()) return found->second;
  Probe& p = all_[key];
  const V3 at{i * kApart, (j + .4) * kApartUp, k * kApart};
  if (field.Within(at)) { p.in = false; return p; }
  double weight[6] = {};
  for (int r = 0; r < rays; ++r) { // evenly over the sphere
    const double y = 1 - 2 * (r + .5) / rays, a = r * 2.399963229728653, h = std::sqrt(std::max(0.0, 1 - y * y));
    const V3 d{h * std::cos(a), y, h * std::sin(a)}, got = field.Seen(at, d, 40, &lit_);
    for (int s = 0; s < 6; ++s) {
      const double c = Dot(d, drift::DirOf(s));
      if (c <= 0) continue;
      p.side[s] = p.side[s] + got * c;
      weight[s] += c;
    }
  }
  for (int s = 0; s < 6; ++s) p.side[s] = p.side[s] * (1 / std::max(1e-9, weight[s]));
  return p;
}

V3 Probes::At(V3 p, V3 n) {
  const V3 q = p + n * .22;
  const double fx = q.x / kApart, fy = q.y / kApartUp - .4, fz = q.z / kApart;
  const int i = static_cast<int>(std::floor(fx)), j = static_cast<int>(std::floor(fy)), k = static_cast<int>(std::floor(fz));
  const double a = fx - i, b = fy - j, c = fz - k;
  V3 sum{}, rough{};
  double w = 0, wr = 0;
  // which of the eight are to be seen from here is asked once for every hand's breadth
  const auto step = [](double v) { return static_cast<uint64_t>(static_cast<int64_t>(std::floor(v * 4)) & 0xfffff); };
  uint16_t& open = open_[(step(q.x) << 43) | (step(q.y) << 23) | (step(q.z) << 3) | static_cast<uint64_t>((i & 1) * 4 + (j & 1) * 2 + (k & 1))];
  const double nn[3] = {n.x * n.x, n.y * n.y, n.z * n.z};
  for (int m = 0; m < 8; ++m) {
    const int di = m & 1, dj = (m >> 1) & 1, dk = m >> 2;
    const double t = (di ? a : 1 - a) * (dj ? b : 1 - b) * (dk ? c : 1 - c) + .0015;
    if (t < .03 && w + wr > 0) continue; // it would not be seen
    const Probe& o = Get(i + di, j + dj, k + dk);
    if (!o.in) continue;
    const V3 got = o.side[n.x > 0 ? 0 : 1] * nn[0] + o.side[n.y > 0 ? 2 : 3] * nn[1] + o.side[n.z > 0 ? 4 : 5] * nn[2];
    rough = rough + got * t;
    wr += t;
    const unsigned bit = 1u << m;
    if (!(open & bit << 8)) open = static_cast<uint16_t>(open | bit << 8 | (field.Clear(q, {(i + di) * kApart, (j + dj + .4) * kApartUp, (k + dk) * kApart}) ? bit : 0));
    if (!(open & bit)) continue;
    sum = sum + got * t;
    w += t;
  }
  if (w > .02) return sum * (1 / w);
  return wr > 0 ? rough * (.5 / wr) : V3{};
}

} // namespace glow
} // namespace yr
