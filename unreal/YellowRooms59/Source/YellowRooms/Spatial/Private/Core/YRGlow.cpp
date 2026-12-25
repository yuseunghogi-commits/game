#include "Core/YRGlow.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace yr {
namespace glow {

namespace {
constexpr double kPi = 3.14159265358979323846;
V3 Mul(V3 a, V3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
} // namespace

void Field::Add(const Upright& u, V3 tone, bool loose) {
  Block b;
  b.p = plan::Oblong({u.x, u.z}, u.hx * 2, u.hz * 2, u.turn);
  b.y0 = u.y0;
  b.y1 = u.y1;
  b.tone = tone;
  b.loose = loose;
  blocks.push_back(b);
}
void Field::Add(const plan::Poly& p, double y0, double y1, V3 tone, plan::P2 lean, plan::P2 from) {
  Block b;
  b.p = p;
  double round = 0; // whoever comes with it turned the other way means the same: inside out nothing would ever meet it
  for (size_t k = 0; k < p.size(); ++k) { const plan::P2 a = p[k] - p[0], e = p[(k + 1) % p.size()] - p[0]; round += a.x * e.z - a.z * e.x; }
  if (round < 0) std::reverse(b.p.begin(), b.p.end());
  b.y0 = y0;
  b.y1 = y1;
  b.lean = lean;
  b.from = from;
  b.tone = tone;
  blocks.push_back(b);
}

Box3 Block::Room() const {
  Box3 o{{1e18, 1e18, 1e18}, {-1e18, -1e18, -1e18}};
  for (const plan::P2& q : p) {
    const double up = Higher(q.x, q.z);
    o.lo = {std::min(o.lo.x, q.x), std::min(o.lo.y, y0 + up), std::min(o.lo.z, q.z)};
    o.hi = {std::max(o.hi.x, q.x), std::max(o.hi.y, y1 + up), std::max(o.hi.z, q.z)};
  }
  return o;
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
  for (const Block& b : blocks) boxes.push_back(drift::Grown(b.Room(), 1e-5));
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
  const double oy = o.y - b.Higher(o.x, o.z), dy = d.y - b.lean.x * d.x - b.lean.z * d.z;
  if (std::fabs(dy) < 1e-12) { if (oy < b.y0 || oy > b.y1) return -1; }
  else {
    double a = (b.y0 - oy) / dy, c = (b.y1 - oy) / dy;
    if (a > c) std::swap(a, c);
    if (a > t0) { t0 = a; const double s = (dy > 0 ? -1 : 1) / std::sqrt(1 + b.lean.x * b.lean.x + b.lean.z * b.lean.z); in = {-b.lean.x * s, s, -b.lean.z * s}; }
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
  if (t1 - t0 < .002) return -1; // it starts on a face and leaves, or only grazes an edge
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
    if (!o.clear && Stops(o, a, d, far, nullptr)) open = false;
    return open;
  });
  return open;
}

Field::Shafts::Shaft& Field::ShaftFrom(V3 p, size_t cell, int nth, const Source& s, Shafts& all) const {
  // a cubic metre, which lies in one cell of the lamps' own grid
  const auto low = [](double v) { return std::floor(v); };
  const V3 lo{x0_ + low(p.x - x0_), low(p.y), z0_ + low(p.z - z0_)};
  const auto part = [](double v) { return static_cast<uint64_t>(static_cast<int64_t>(v)) & 0x1fffff; };
  std::vector<Shafts::Shaft>& of = all.at_[part(lo.x - x0_) << 42 | part(lo.y) << 21 | part(lo.z - z0_)];
  if (of.empty()) of.resize(static_cast<size_t>(first_[cell + 1] - first_[cell]));
  Shafts::Shaft& shaft = of[static_cast<size_t>(nth)];
  if (shaft.first >= 0) return shaft;
  const V3 r{std::fabs(s.along.x) + std::fabs(s.over.x) + s.wide, std::fabs(s.along.y) + std::fabs(s.over.y) + s.wide, std::fabs(s.along.z) + std::fabs(s.over.z) + s.wide}, more{.02, .02, .02};
  shaft.first = static_cast<int>(all.blocks_.size());
  tree_.Between({lo - more, lo + V3{1, 1, 1} + more}, {s.at - r, s.at + r}, [&](int k) { if (!blocks[static_cast<size_t>(k)].clear) all.blocks_.push_back(k); });
  shaft.count = static_cast<int>(all.blocks_.size()) - shaft.first;
  return shaft;
}

double Field::Share(V3 p, const Source& s, int end, const Shafts& all, Shafts::Shaft& shaft, bool* inside) const {
  const double size = Length(s.along);
  const auto Sees = [&](V3 to) {
    if (!shaft.count) return true;
    const V3 e = to - p;
    const double far = Length(e);
    const V3 d = e * (1 / far);
    if (shaft.last >= 0 && Stops(blocks[static_cast<size_t>(shaft.last)], p, d, far, inside)) return false;
    for (int k = shaft.first; k < shaft.first + shaft.count; ++k) {
      const int q = all.blocks_[static_cast<size_t>(k)];
      if (q != shaft.last && Stops(blocks[static_cast<size_t>(q)], p, d, far, inside)) { shaft.last = q; return false; }
    }
    return true;
  };
  if (Length(s.over) > .05) { // the corners of a window, and what lies between them where they disagree
    int seen = 0;
    for (int k = 0; k < 4; ++k) seen += Sees(s.at + s.along * (k & 1 ? .85 : -.85) + s.over * (k & 2 ? .85 : -.85));
    if (seen == 0 || seen == 4) return seen / 4;
    seen += Sees(s.at);
    for (int k = 0; k < 4; ++k) seen += Sees(k < 2 ? s.at + s.along * (k ? .8 : -.8) : s.at + s.over * (k & 1 ? .8 : -.8));
    return seen / 9.0;
  }
  if (size > .05) {
    const double a = end > 0 ? .06 : -.94, b = end < 0 ? -.06 : .94;
    const auto at = [&](double t) { return Sees(s.at + s.along * (a + (b - a) * t)); };
    const bool one = at(0), other = at(1);
    if (one == other) return one;
    return (1 + at(.25) + at(.5) + at(.75)) / 5.0;
  }
  if (s.wide < .02) return Sees(s.at);
  const V3 d = drift::Unit(s.at - p), side = drift::Unit(Cross(d, std::fabs(d.y) < .95 ? V3{0, 1, 0} : V3{1, 0, 0})), up = Cross(side, d);
  const auto rim = [&](int k) { // flatter than it is wide: most hang close under a ceiling
    const double a = kPi / 3 * k;
    V3 q = side * (s.wide * std::cos(a)) + up * (s.wide * std::sin(a));
    q.y *= .4;
    return Sees(s.at + q);
  };
  const int three = rim(0) + rim(2) + rim(4);
  if (three == 0 || three == 3) return three / 3;
  return (three + rim(1) + rim(3) + rim(5) + Sees(s.at)) / 7.0;
}

bool Field::Within(V3 p, bool loose) const {
  bool in = false;
  tree_.Near({p, p}, [&](int k) {
    const Block& b = blocks[static_cast<size_t>(k)];
    if (b.clear || (b.loose && !loose)) return true;
    const double y = p.y - b.Higher(p.x, p.z);
    in = y > b.y0 && y < b.y1 && plan::Inside(b.p, {p.x, p.z});
    return !in;
  });
  return in;
}

double Field::Until(V3 a, V3 b) const {
  const V3 e = b - a;
  const double all = Length(e);
  if (all < 1e-6) return 1;
  const V3 d = e * (1 / all);
  double far = all;
  tree_.Along(a, d, &far, [&](int k) {
    const Block& o = blocks[static_cast<size_t>(k)];
    if (o.clear || o.loose) return true;
    const double t = Meets(o, a, d, far, nullptr);
    if (t >= 0 && t < far) far = t;
    return true;
  });
  return far / all;
}

V3 Field::Direct(V3 p, V3 n, V3* led, Shafts* soft, double near) const {
  constexpr double kLow = .12; // light that only just grazes a surface would bring out more relief than there is
  V3 sum{};
  const V3 from = p + n * .012;
  if (sun.x + sun.y + sun.z > 0) {
    const double c = Dot(n, sunFrom);
    if (c > 0 && Clear(from, from + sunFrom * 400)) {
      sum = sum + sun * (c / kPi);
      if (led) *led = *led + sunFrom * (Tone(sun) * c / (kPi * std::max(c, kLow)));
    }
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
      const V3 to = s.at + s.along * (parts == 1 ? 0.0 : q ? .5 : -.5) - from;
      const double d2 = Dot(to, to), l = std::sqrt(d2);
      if (l > s.reach || l < 1e-6) continue;
      const double h = Dot(n, to);
      if (h <= 0) continue;
      const double off = std::max(h, near), e2 = d2 - h * h + off * off, c = off / std::sqrt(e2);
      const bool all = s.face.x == 0 && s.face.y == 0 && s.face.z == 0;
      const double way = all ? 1 : s.round + (1 - s.round) * std::max(0.0, -Dot(s.face, to) / l);
      const double edge = l / s.reach, fade = 1 - edge * edge * edge * edge;
      const double give = way * c * fade * fade / ((e2 + .02) * kPi * parts);
      if (give * (s.power.x + s.power.y + s.power.z) < faint) continue;
      bool inside = false; // some of the thing it belongs to is bound to be in the way
      const double seen = (soft ? Share(from, s, parts == 1 ? 0 : q ? 1 : -1, *soft, ShaftFrom(p, cell, k - first_[cell], s, *soft), &inside) : Clear(from, from + to)) * (inside ? .5 : 1);
      if (seen <= 0) continue;
      sum = sum + s.power * (give * seen);
      if (led) *led = *led + to * (Tone(s.power) * give * seen / (l * std::max(c, kLow)));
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
  // the spot a lamp lights right beside itself is so bright and so small that few rays find it: the light of a room would be blotched
  constexpr double kBeside = 1.2;
  const auto back = [&](V3 lit) { return b.shine + V3{lit.x * b.tone.x / (1 - around * b.tone.x), lit.y * b.tone.y / (1 - around * b.tone.y), lit.z * b.tone.z / (1 - around * b.tone.z)}; };
  if (!known) return back(Direct(p, n, nullptr, nullptr, kBeside));
  // many rays end close to each other: the light is asked for once in every patch of a face
  const auto part = [](double v, double by) { return static_cast<uint64_t>(static_cast<int64_t>(std::floor(v * by)) & 0x3ffff); };
  const uint64_t way = static_cast<uint64_t>(std::lround((n.x + 1) * 7)) * 225 + static_cast<uint64_t>(std::lround((n.y + 1) * 7)) * 15 + static_cast<uint64_t>(std::lround((n.z + 1) * 7));
  const uint64_t key = ((part(p.x - n.x * .02, 1.3) * 0x40000 + part(p.z - n.z * .02, 1.3)) * 0x1000 + (part(p.y - n.y * .02, 1.6) & 0xfff)) ^ (way * 0x9e3779b97f4a7c15ull);
  const auto found = known->find(key);
  if (found != known->end()) return back(found->second);
  const V3 lit = Direct(p, n, nullptr, nullptr, kBeside);
  (*known)[key] = lit;
  return back(lit);
}

// ---------------------------------------------------------------------------------------------------- the walls of a plan

Walls::Walls(const plan::Plan& m, const std::function<bool(const plan::Side&)>& stands) : m_(m), more_(m.sides.size()) {
  constexpr double kSame = .003;
  struct Start { double x; size_t side; };
  std::vector<Start> starts;
  starts.reserve(m.sides.size());
  for (size_t k = 0; k < m.sides.size(); ++k) starts.push_back({m.sides[k].a.x, k});
  std::sort(starts.begin(), starts.end(), [](const Start& a, const Start& b) { return a.x != b.x ? a.x < b.x : a.side < b.side; });
  for (size_t k = 0; k < m.sides.size(); ++k) {
    const plan::Side& s = m.sides[k];
    const plan::P2 d = plan::Unit(s.b - s.a);
    // of the walls that begin where this one ends, the one that goes on along the same solid: it turns least to the left
    double least = 1e9;
    size_t next = 0;
    for (auto at = std::lower_bound(starts.begin(), starts.end(), s.b.x - kSame, [](const Start& a, double x) { return a.x < x; }); at != starts.end() && at->x <= s.b.x + kSame; ++at) {
      const plan::Side& o = m.sides[at->side];
      if (at->side == k || std::fabs(o.a.z - s.b.z) > kSame) continue;
      const plan::P2 e = plan::Unit(o.b - o.a);
      const double turn = std::atan2(d.x * e.z - d.z * e.x, d.x * e.x + d.z * e.z);
      if (turn < least) { least = turn; next = at->side; }
    }
    if (least > 3 || least < .01) continue; // none, or the wall turns away: behind it the two overlap
    if (stands && !(stands(s) && stands(m.sides[next]))) continue;
    const double more = std::min(3.0, std::tan(least / 2)) + .2;
    more_[k].b = more;
    more_[next].a = more;
  }
}

plan::Poly Walls::Of(size_t k, double in, double thick) const {
  const plan::Side& s = m_.sides[k];
  const plan::P2 d = plan::Unit(s.b - s.a);
  const Ends& e = more_[k];
  const double far = in + thick;
  return {s.a - s.n * in - d * (e.a * in), s.b - s.n * in + d * (e.b * in), s.b - s.n * far + d * (e.b * far), s.a - s.n * far - d * (e.a * far)};
}

// ---------------------------------------------------------------------------------------------------- the light in the air

const Probes::Probe& Probes::Get(int i, int j, int k, bool fine) {
  const uint64_t key = (static_cast<uint64_t>(static_cast<uint32_t>(i + 16384)) << 42) ^ (static_cast<uint64_t>(static_cast<uint32_t>(j + 16384)) << 21) ^ static_cast<uint64_t>(static_cast<uint32_t>(k + 16384));
  const auto made = (fine ? small_ : all_).try_emplace(key);
  Probe& p = made.first->second;
  if (!made.second) return p;
  const V3 at = Place(i, j, k, fine);
  if (field.Within(at)) p.in = false;
  else Fill(p, at);
  return p;
}

const Probes::Probe& Probes::Beside(V3 q) {
  constexpr double kCellOf = .8;
  const auto part = [](double v) { return static_cast<uint64_t>(static_cast<int64_t>(std::floor(v / kCellOf))) & 0x1fffff; };
  std::vector<Own>& of = own_[part(q.x) << 42 | part(q.y) << 21 | part(q.z)];
  for (const Own& o : of) if (field.Clear(q, o.at)) return o.probe;
  of.push_back({q, {}});
  Fill(of.back().probe, q);
  return of.back().probe;
}

void Probes::Fill(Probe& p, V3 at) {
  double weight[6] = {};
  struct Met { V3 d, got; };
  std::vector<Met> met;
  met.reserve(static_cast<size_t>(rays));
  double mean = 0;
  for (int r = 0; r < rays; ++r) { // evenly over the sphere
    const double y = 1 - 2 * (r + .5) / rays, a = r * 2.399963229728653, h = std::sqrt(std::max(0.0, 1 - y * y));
    const V3 d{h * std::cos(a), y, h * std::sin(a)};
    met.push_back({d, field.Seen(at, d, 40, &lit_)});
    mean += Tone(met.back().got) / rays;
  }
  // Each stands for all that lies round it. Where one found something far brighter than the rest did, as a lit hall through
  // the door of a dark room, a few more tell how much of its share that fills: or one corner of the room would glow.
  constexpr double kBright = 4;
  constexpr int kMore = 11;
  const double wide = std::tan(std::acos(1 - 2.0 / rays));
  for (Met& m : met) {
    if (Tone(m.got) <= kBright * mean || Tone(m.got) < .05) continue;
    const V3 t = drift::Unit(Cross(std::fabs(m.d.y) < .9 ? V3{0, 1, 0} : V3{1, 0, 0}, m.d)), b = Cross(m.d, t);
    for (int k = 0; k < kMore; ++k) {
      const double r = wide * std::sqrt((k + 1.0) / kMore), a = k * 2.399963229728653;
      m.got = m.got + field.Seen(at, drift::Unit(m.d + t * (r * std::cos(a)) + b * (r * std::sin(a))), 40, &lit_);
    }
    m.got = m.got * (1.0 / (kMore + 1));
  }
  for (const Met& m : met) {
    const V3 d = m.d, got = m.got;
    for (int s = 0; s < 6; ++s) {
      const double c = Dot(d, drift::DirOf(s));
      if (c <= 0) continue;
      p.side[s] = p.side[s] + got * c;
      weight[s] += c;
    }
  }
  for (int s = 0; s < 6; ++s) p.side[s] = p.side[s] * (1 / std::max(1e-9, weight[s]));
}

Probes::Mix Probes::Eight(V3 p, V3 n, V3 q, bool fine) {
  const double by = fine ? kApart / 3 : kApart, fx = q.x / by, fy = q.y / (fine ? kApartUp / 2 : kApartUp) - .4, fz = q.z / by;
  const int i = static_cast<int>(std::floor(fx)), j = static_cast<int>(std::floor(fy)), k = static_cast<int>(std::floor(fz));
  const double a = fx - i, b = fy - j, c = fz - k;
  // which of the eight are to be seen from here is asked once for every hand's breadth
  const auto step = [](double v) { return static_cast<uint64_t>(static_cast<int64_t>(std::floor(v * 4)) & 0xfffff); };
  uint16_t& open = open_[(fine ? 1ull << 63 : 0) | (step(q.x) << 43) | (step(q.y) << 23) | (step(q.z) << 3) | static_cast<uint64_t>((i & 1) * 4 + (j & 1) * 2 + (k & 1))];
  Mix o;
  double all = 0;
  for (int pass = 0; pass < 2 && o.w <= 0; ++pass) for (int m = 0; m < 8; ++m) { // those that count for little only where there are no others
    const int di = m & 1, dj = (m >> 1) & 1, dk = m >> 2;
    const V3 at = Place(i + di, j + dj, k + dk, fine), to = at - p;
    // what is behind the surface does not light it, though one may see it from here through a door
    const double before = std::min(1.0, (Dot(to, n) / std::max(1e-6, Length(to)) + .1) / .3);
    if (before <= 0) continue;
    const double t = ((di ? a : 1 - a) * (dj ? b : 1 - b) * (dk ? c : 1 - c) + .0015) * before;
    if (!pass) all += t;
    if ((t < .03) != (pass == 1)) continue;
    const unsigned bit = 1u << m;
    if (!(open & bit << 8)) open = static_cast<uint16_t>(open | bit << 8 | (field.Clear(q, at) ? bit : 0));
    if (!(open & bit)) continue;
    const Probe& one = Get(i + di, j + dj, k + dk, fine);
    if (one.in) o.Add(one, n, t);
  }
  o.seen = all > 0 ? std::min(1.0, o.w / all) : 0;
  return o;
}

void Probes::Mix::Add(const Probe& o, V3 n, double t) {
  light = light + (o.side[n.x > 0 ? 0 : 1] * (n.x * n.x) + o.side[n.y > 0 ? 2 : 3] * (n.y * n.y) + o.side[n.z > 0 ? 4 : 5] * (n.z * n.z)) * t;
  // half of what two opposite directions differ by is what a lean towards the brighter one brings
  lean = lean + V3{Tone(o.side[0]) - Tone(o.side[1]), Tone(o.side[2]) - Tone(o.side[3]), Tone(o.side[4]) - Tone(o.side[5])} * (.5 * t);
  w += t;
}

V3 Probes::At(V3 p, V3 n, V3* led) {
  const V3 q = p + n * .22;
  Mix wide = Eight(p, n, q, false);
  // where walls hide most of the lattice (a narrow way, a closet), what is left of it would light all the wall alike up to a hard edge
  const double k = std::min(1.0, std::max(0.0, (wide.seen - .3) / .4)), much = wide.w > 0 ? k * k * (3 - 2 * k) : 0;
  if (much < 1) {
    Mix close = Eight(p, n, q, true);
    if (close.w <= 0) { close = {}; close.Add(Beside(q), n, 1); }
    const double x = much > 0 ? much / wide.w : 0, y = (1 - much) / close.w;
    wide.light = wide.light * x + close.light * y;
    wide.lean = wide.lean * x + close.lean * y;
    wide.w = 1;
  }
  if (led) *led = *led + wide.lean * (1 / wide.w);
  return wide.light * (1 / wide.w);
}

V3 Probes::Nook(V3 p, V3 n) {
  constexpr int kRays = 18;
  constexpr double kNear = 1.3;
  struct Dir { double x, z, up; };
  static const std::array<Dir, kRays> dirs = [] { // each as much of the half sphere as counts for as much light
    std::array<Dir, kRays> d{};
    for (int k = 0; k < kRays; ++k) { const double r = std::sqrt((k + .5) / kRays), a = k * 2.399963229728653; d[static_cast<size_t>(k)] = {r * std::cos(a), r * std::sin(a), std::sqrt(1 - r * r)}; }
    return d;
  }();
  const V3 t = std::fabs(n.y) < .9 ? drift::Unit(Cross(V3{0, 1, 0}, n)) : drift::Unit(Cross(V3{0, 0, 1}, n)), b = Cross(n, t), from = p + n * .015;
  const auto cell = [](double v) { return static_cast<int64_t>(std::floor(v)); };
  const int64_t i = cell(from.x), j = cell(from.y), l = cell(from.z);
  const auto part = [](int64_t v) { return static_cast<uint64_t>(v) & 0x1fffff; };
  const auto found = close_.try_emplace(part(i) << 42 | part(j) << 21 | part(l));
  std::vector<Close>& near = found.first->second;
  if (found.second) {
    const V3 lo{static_cast<double>(i), static_cast<double>(j), static_cast<double>(l)}, r{kNear, kNear, kNear};
    field.tree_.Near({lo - r, lo + V3{1, 1, 1} + r}, [&](int k) {
      near.push_back({k, field.blocks[static_cast<size_t>(k)].Room()});
      return true;
    });
  }
  // of those, what lies before the surface and within reach
  int some[48], count = 0;
  for (const Close& q : near) {
    const V3 a = q.box.lo - from, c = q.box.hi - from;
    const double ahead = std::max(a.x * n.x, c.x * n.x) + std::max(a.y * n.y, c.y * n.y) + std::max(a.z * n.z, c.z * n.z);
    if (ahead <= .002) continue;
    const V3 gap{std::max(0.0, std::max(a.x, -c.x)), std::max(0.0, std::max(a.y, -c.y)), std::max(0.0, std::max(a.z, -c.z))};
    if (Dot(gap, gap) >= kNear * kNear || count == 48) continue;
    some[count++] = q.block;
  }
  if (!count) return {1, 1, 1};
  V3 lost{};
  bool within = false;
  for (const Dir& d : dirs) {
    const V3 to = t * d.x + b * d.z + n * d.up;
    double far = kNear;
    int k = -1;
    for (int q = 0; q < count; ++q) {
      const Block& e = field.blocks[static_cast<size_t>(some[q])];
      const double at = field.Meets(e, from, to, far, nullptr);
      if (at == 0 && e.loose) within = true;
      else if (at >= 0 && at < far) { far = at; k = some[q]; }
    }
    if (k < 0) continue;
    const Block& o = field.blocks[static_cast<size_t>(k)];
    if (o.clear || o.shine.x + o.shine.y + o.shine.z > 0) continue;
    const double by = 1 - far / kNear, w = by * by;
    const auto left = [](double tone) { return 1 - std::min(.9, tone * 1.2); };
    lost = lost + V3{left(o.tone.x), left(o.tone.y), left(o.tone.z)} * w;
  }
  return (V3{1, 1, 1} - lost * (1.0 / kRays)) * (within ? .8 : 1);
}

V3 Probes::All(V3 p, V3 n, V3 more, V3* way, double* lamps) {
  const auto step = [](double v, double by) { return static_cast<uint64_t>(static_cast<int64_t>(std::floor(v * by))); };
  uint64_t key = 1469598103934665603ull;
  for (const uint64_t v : {step(p.x, 22), step(p.y, 22), step(p.z, 22), step(n.x, 6), step(n.y, 6), step(n.z, 6)}) { key = (key ^ v) * 1099511628211ull; key ^= key >> 31; }
  const auto found = round_.try_emplace(key);
  Round& r = found.first->second;
  if (found.second) r.light = Mul(At(p, n, &r.way) + more, Nook(p, n));
  if (way) *way = *way + r.way;
  const V3 lamp = Direct(p, n, way), all = lamp + r.light;
  if (lamps) *lamps = Tone(all) > 1e-6 ? std::min(1.0, Tone(lamp) / Tone(all)) : 0;
  return all;
}

} // namespace glow
} // namespace yr
