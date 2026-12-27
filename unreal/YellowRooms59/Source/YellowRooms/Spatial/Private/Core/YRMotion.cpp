#include "Core/YRMotion.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace yr {
namespace motion {

int Before(int bone) {
  static const int of[kBones] = {-1, kHips, kBelly, kRibs, kNape, kRibs, kCollarL, kUpperArmL, kLowerArmL, kRibs, kCollarR, kUpperArmR, kLowerArmR, kHips, kUpperLegL, kLowerLegL, kHips, kUpperLegR, kLowerLegR};
  return of[bone];
}

Quat operator*(const Quat& a, const Quat& b) {
  return {a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z, a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w};
}
Quat Back(const Quat& q) { return {q.w, -q.x, -q.y, -q.z}; }

Quat Mixed(const Quat& a, const Quat& b, double t) {
  const double s = a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z < 0 ? -t : t, r = 1 - t;
  Quat q{a.w * r + b.w * s, a.x * r + b.x * s, a.y * r + b.y * s, a.z * r + b.z * s};
  const double l = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
  if (l < 1e-9) return a;
  return {q.w / l, q.x / l, q.y / l, q.z / l};
}

Quat TurnBy(const Spin& s) {
  const double a = std::sqrt(s.x * s.x + s.y * s.y + s.z * s.z);
  if (a < 1e-9) return {1, s.x / 2, s.y / 2, s.z / 2};
  const double k = std::sin(a / 2) / a;
  return {std::cos(a / 2), s.x * k, s.y * k, s.z * k};
}
Spin SpinOf(const Quat& q) {
  const double sign = q.w < 0 ? -1 : 1, l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z);
  if (l < 1e-9) return {2 * sign * q.x, 2 * sign * q.y, 2 * sign * q.z};
  const double k = sign * 2 * std::atan2(l, std::abs(q.w)) / l;
  return {q.x * k, q.y * k, q.z * k};
}

Frame Mixed(const Frame& a, const Frame& b, double t) {
  if (t <= 0) return a;
  if (t >= 1) return b;
  Frame f;
  for (size_t k = 0; k < f.turn.size(); ++k) f.turn[k] = Mixed(a.turn[k], b.turn[k], t);
  for (int k = 0; k < 3; ++k) f.shift[k] = a.shift[k] * (1 - t) + b.shift[k] * t;
  return f;
}

namespace {
// ------------------------------------------------------------------ the recordings

struct Stretch0 { Reel reel; int count; bool both; };
#include "YRMotionData.inl"

struct V { double x = 0, y = 0, z = 0; };
V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V Turned(const Quat& q, V v) {
  const V u{q.x, q.y, q.z}, c{u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x}, d{c.x + q.w * v.x, c.y + q.w * v.y, c.z + q.w * v.z};
  return {v.x + 2 * (u.y * d.z - u.z * d.y), v.y + 2 * (u.z * d.x - u.x * d.z), v.z + 2 * (u.x * d.y - u.y * d.x)};
}
// a figure 1.75 m tall whose legs are .835 m from hip to ankle
constexpr double kLeg = .835;
V Pelvis(const Frame& f) { return {f.shift[0], .95 / kLeg + f.shift[1], f.shift[2] + .01 / kLeg}; }
struct Leg { V hip, knee, ankle, ball; Quat sole; };
Leg LegOf(const Frame& f, bool left) {
  const size_t b = left ? kUpperLegL : kUpperLegR;
  const Quat &h = f.turn[kHips], up = h * f.turn[b], low = up * f.turn[b + 1];
  Leg l;
  l.hip = Pelvis(f) + Turned(h, {(left ? -.088 : .088) / kLeg, -.03 / kLeg, -.005 / kLeg});
  l.knee = l.hip + Turned(up, {0, -.420 / kLeg, 0});
  l.ankle = l.knee + Turned(low, {0, -.415 / kLeg, 0});
  l.sole = low * f.turn[b + 2];
  l.ball = l.ankle + Turned(l.sole, {(left ? -.008 : .008) / kLeg, -.085 / kLeg, -.125 / kLeg});
  return l;
}
V HandOf(const Frame& f, bool left) {
  const size_t b = left ? kCollarL : kCollarR;
  const double s = left ? -1 : 1;
  const Quat belly = f.turn[kHips] * f.turn[kBelly], ribs = belly * f.turn[kRibs], collar = ribs * f.turn[b], up = collar * f.turn[b + 1], low = up * f.turn[b + 2];
  return Pelvis(f) + Turned(f.turn[kHips], {0, .17, 0}) + Turned(belly, {0, .19, 0}) + Turned(ribs, {0, .21, 0}) + Turned(collar, {s * .20, 0, 0}) + Turned(up, {s * .33, 0, 0}) + Turned(low, {s * .30, 0, 0});
}

struct Kept { std::array<std::array<float, 4>, kBones> turn; float shift[3], x, z, w; uint8_t down; };
constexpr int kMarks = 32; // the first nine: where it goes
constexpr size_t kWhere = 9;
constexpr int kPiece = 24; // moments: more or less a step
struct Library {
  std::vector<Kept> all;
  std::vector<int> of; // the stretch of each
  std::vector<Stretch> stretches;
  std::vector<std::array<float, kMarks>> marks[2]; // plain and in a mirror
  double usual[kReels] = {}, most[kReels] = {};
  struct Still { bool is[kReels] = {}; bool& operator[](Reel r) { return is[static_cast<int>(r)]; } bool operator[](Reel r) const { return is[static_cast<int>(r)]; } } still; // nobody goes anywhere in it
};

/** The characters of the text, one after another. */
struct Reader {
  size_t piece = 0, at = 0;
  static int Of(char c) {
    static const std::array<int8_t, 128> value = [] {
      std::array<int8_t, 128> v{};
      const char* all = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz!#$%&()*+,-./:;<=>@[]^_`{|}~";
      for (int k = 0; all[k]; ++k) v[static_cast<size_t>(all[k])] = static_cast<int8_t>(k);
      return v;
    }();
    return value[static_cast<size_t>(c) & 127];
  }
  int Next() {
    if (!kText[piece][at]) { ++piece; at = 0; }
    return Of(kText[piece][at++]);
  }
  int Number() {
    int m = Next();
    if (m >= 80) { m = Next(); m = m * 64 + Next(); m = m * 64 + Next(); }
    return m & 1 ? -(m + 1) / 2 : m / 2;
  }
};

constexpr double kW[kMarks] = { // what a difference in each of them weighs
  1.5, 1.5, .55, 1.25, 1.25, .50, 1.05, 1.05, .45,
  1.7, 1.4, 1.7, 1.7, 1.4, 1.7, .20, .20, .20, .20, .20, .20,
  .30, .30, .30, 1.6, .55, .55, .55, .55, .55, .55, .0};

/** The path from a moment on: {x, z, turn} after so many seconds. */
void PathFrom(const Library& l, int k, int end, float* out) {
  double x = 0, z = 0, a = 0;
  int at = k, n = 0;
  for (size_t s = 0; s < 3; ++s) {
    for (const int to = static_cast<int>(kSoon[s] * kRate + .5); n < to; ++n) {
      const Kept& q = l.all[static_cast<size_t>(at)];
      x += (q.x * std::cos(a) + q.z * std::sin(a)) / kRate;
      z += (q.z * std::cos(a) - q.x * std::sin(a)) / kRate;
      a += q.w / kRate;
      if (at + 1 < end) ++at;
    }
    out[s * 3] = static_cast<float>(x); out[s * 3 + 1] = static_cast<float>(z); out[s * 3 + 2] = static_cast<float>(a);
  }
}

Frame FrameOf(const Kept& k, bool mirrored) {
  Frame f;
  for (size_t b = 0; b < static_cast<size_t>(kBones); ++b) {
    size_t from = b;
    if (mirrored) from = b >= kCollarL && b <= kPalmL ? b + 4 : b >= kCollarR && b <= kPalmR ? b - 4 : b >= kUpperLegL && b <= kSoleL ? b + 3 : b >= kUpperLegR ? b - 3 : b;
    const auto& t = k.turn[from];
    const double s = mirrored ? -1 : 1;
    f.turn[b] = {t[0], t[1], t[2] * s, t[3] * s};
  }
  f.shift[0] = mirrored ? -k.shift[0] : k.shift[0]; f.shift[1] = k.shift[1]; f.shift[2] = k.shift[2];
  return f;
}

Library Decoded() {
  Library l;
  Reader r;
  int first = 0;
  for (const Stretch0& s : kStretches) {
    const size_t n = static_cast<size_t>(s.count), from = l.all.size();
    l.all.resize(from + n);
    l.of.resize(from + n, static_cast<int>(l.stretches.size()));
    l.stretches.push_back({s.reel, first, s.count, s.both});
    first += s.count;
    for (int c = 0; c < 63; ++c) {
      int v = 0, d = 0;
      for (size_t k = 0; k < n; ++k) {
        d += r.Number();
        v += d;
        Kept& to = l.all[from + k];
        if (c < kBones * 3) to.turn[static_cast<size_t>(c / 3)][static_cast<size_t>(c % 3 + 1)] = static_cast<float>(v / 300.0);
        else if (c < 60) to.shift[c - 57] = static_cast<float>(v / 600.0);
        else (c == 60 ? to.x : c == 61 ? to.z : to.w) = static_cast<float>(v / (c == 62 ? 30.0 : 60.0));
      }
    }
    for (size_t k = 0; k < n; ++k) l.all[from + k].down = static_cast<uint8_t>(r.Number());
    // somebody who stands: what trembles is the rounding
    if (std::abs(l.all[from].z) + std::abs(l.all[from + n / 2].z) < .02 && n > 60) {
      const std::vector<Kept> was(l.all.begin() + static_cast<std::ptrdiff_t>(from), l.all.end());
      for (size_t k = 0; k < n; ++k) {
        Kept& to = l.all[from + k];
        const auto Smooth = [&](auto get) { double sum = 0, all = 0; for (int e = -5; e <= 5; ++e) { const int q = static_cast<int>(k) + e; if (q < 0 || q >= static_cast<int>(n)) continue; const double w = 6 - std::abs(e); sum += w * get(was[static_cast<size_t>(q)]); all += w; } return static_cast<float>(sum / all); };
        for (size_t b = 0; b < static_cast<size_t>(kBones); ++b) for (size_t a = 1; a < 4; ++a) to.turn[b][a] = Smooth([&](const Kept& q) { return static_cast<double>(q.turn[b][a]); });
        for (size_t a = 0; a < 3; ++a) to.shift[a] = Smooth([&](const Kept& q) { return static_cast<double>(q.shift[a]); });
      }
    }
    for (size_t k = 0; k < n; ++k) for (auto& t : l.all[from + k].turn) t[0] = std::sqrt(std::max(0.f, 1 - t[1] * t[1] - t[2] * t[2] - t[3] * t[3]));
  }
  // what each moment is known by
  const size_t all = l.all.size();
  for (int m = 0; m < 2; ++m) {
    l.marks[m].resize(all);
    std::vector<std::array<V, 5>> at(all);
    for (size_t k = 0; k < all; ++k) {
      const Frame f = FrameOf(l.all[k], m == 1);
      at[k] = {LegOf(f, true).ankle, LegOf(f, false).ankle, HandOf(f, true), HandOf(f, false), V{f.shift[0], f.shift[1], f.shift[2]}};
    }
    for (const Stretch& s : l.stretches) for (int k = s.first; k < s.first + s.count; ++k) {
      auto& to = l.marks[m][static_cast<size_t>(k)];
      PathFrom(l, k, s.first + s.count, to.data());
      if (m) for (size_t e : {0u, 2u, 3u, 5u, 6u, 8u}) to[e] = -to[e];
      const int before = std::max(s.first, k - 1), after = std::min(s.first + s.count - 1, k + 1);
      const auto &a = at[static_cast<size_t>(k)], &p = at[static_cast<size_t>(before)], &q = at[static_cast<size_t>(after)];
      const double per = static_cast<double>(kRate) / std::max(1, after - before);
      const auto Put = [&](size_t to_, V v) { to[to_] = static_cast<float>(v.x); to[to_ + 1] = static_cast<float>(v.y); to[to_ + 2] = static_cast<float>(v.z); };
      const auto Goes = [&](size_t e) { return V{(q[e].x - p[e].x) * per, (q[e].y - p[e].y) * per, (q[e].z - p[e].z) * per}; };
      Put(9, a[0]); Put(12, a[1]); Put(15, Goes(0)); Put(18, Goes(1)); Put(21, Goes(4));
      to[24] = static_cast<float>(a[4].y);
      Put(25, a[2]); Put(28, a[3]);
      to[31] = 0;
      for (size_t e = 0; e < static_cast<size_t>(kMarks); ++e) to[e] *= static_cast<float>(kW[e]);
    }
  }
  for (int r0 = 0; r0 < kReels; ++r0) {
    std::vector<double> v;
    for (const Stretch& s : l.stretches) if (static_cast<int>(s.reel) == r0) for (int k = s.first; k < s.first + s.count; ++k) v.push_back(-l.all[static_cast<size_t>(k)].z);
    if (v.empty()) continue;
    std::sort(v.begin(), v.end());
    l.usual[r0] = std::max(0.0, v[v.size() / 2]);
    l.most[r0] = std::max(0.0, v[v.size() * 85 / 100]);
    l.still.is[r0] = l.most[r0] < .1;
  }
  return l;
}
const Library& Lib() { static const Library l = Decoded(); return l; }

/** What it costs to go on from there. */
float Cost(const std::array<float, kMarks>& a, const std::array<float, kMarks>& q, float most) {
  float where = 0;
  for (size_t e = 0; e < kWhere; ++e) { const float d = a[e] - q[e]; where += d * d; }
  if (where > most) return where;
  float how = 0;
  for (size_t e = kWhere; e < static_cast<size_t>(kMarks); ++e) { const float d = a[e] - q[e]; how += d * d; }
  return where + how;
}
} // namespace

void Ready() { Lib(); }
int Moments() { return static_cast<int>(Lib().all.size()); }
int Stretches() { return static_cast<int>(Lib().stretches.size()); }
const Stretch& StretchOf(int k) { return Lib().stretches[static_cast<size_t>(k)]; }
double Usual(Reel r) { return Lib().usual[static_cast<int>(r)]; }
double Most(Reel r) { return Lib().most[static_cast<int>(r)]; }

Frame At(int moment, double part, bool mirrored) {
  const Library& l = Lib();
  const Frame a = FrameOf(l.all[static_cast<size_t>(moment)], mirrored);
  const Stretch& s = l.stretches[static_cast<size_t>(l.of[static_cast<size_t>(moment)])];
  if (part <= 0 || moment + 1 >= s.first + s.count) return a;
  return Mixed(a, FrameOf(l.all[static_cast<size_t>(moment) + 1], mirrored), part);
}

Foot FootOf(const Frame& f, bool left) {
  const Leg l = LegOf(f, left);
  const V to = Turned(l.sole, {0, 0, -1});
  // which way it points when it is flat: about the way its side shows
  const V side = Turned(l.sole, {1, 0, 0});
  return {l.ball.x, l.ball.z, l.ankle.y, std::abs(to.y) < .8 ? std::atan2(-to.x, -to.z) : std::atan2(-side.z, side.x)};
}

void Move(Mover& m, Cast cast, const Wish& wish, double dt) {
  const Library& l = Lib();
  if (!cast) return;
  const auto SpanOf = [&](int k) -> const Stretch& { return l.stretches[static_cast<size_t>(l.of[static_cast<size_t>(k)])]; };
  const bool first = m.moment < 0;

  // on with the recording
  if (!first) {
    const Kept& k = l.all[static_cast<size_t>(m.moment)];
    const double here = -k.z, much = std::clamp((wish.speed + .14) / (std::max(0.0, here) + .14), .35, 2.2);
    const double rate = std::clamp(std::sqrt(much), .86, 1.17), longer = std::clamp(much / rate, .45, 1.65), soon = 1 - std::exp(-dt / .10);
    m.rate += (rate - m.rate) * soon;
    m.longer += (longer - m.longer) * soon;
    const Stretch& s = SpanOf(m.moment);
    m.part += dt * kRate * m.rate * (m.back ? -1 : 1);
    while (m.part >= 1) { m.part -= 1; if (m.moment + 2 < s.first + s.count) ++m.moment; else { m.part = l.still[s.reel] ? .999 : 0; m.back = l.still[s.reel]; break; } }
    while (m.part < 0) { m.part += 1; if (m.moment > s.first) --m.moment; else { m.part = 0; m.back = false; } }
  }
  m.held += dt;
  m.looked += dt;

  // is there a moment that fits better?
  int to = -1;
  bool mirrored = false;
  const bool wrong = first || !(cast & Only(SpanOf(m.moment).reel));
  const int left = first ? 0 : SpanOf(m.moment).first + SpanOf(m.moment).count - 1 - m.moment;
  // somebody who stands and means to go on standing needs none
  double much = std::abs(wish.speed);
  for (int k = 0; k < 3; ++k) much += std::abs(wish.x[k]) + std::abs(wish.z[k]);
  const bool rests = much < .06, resting = !first && l.still[SpanOf(m.moment).reel];
  if (first && rests) {
    int n = 0;
    for (const Stretch& s : l.stretches) if ((cast & Only(s.reel)) && l.still[s.reel]) n += s.count - 1;
    if (n > 0) {
      n = static_cast<int>(m.seed % static_cast<uint32_t>(n));
      for (const Stretch& s : l.stretches) if ((cast & Only(s.reel)) && l.still[s.reel]) { if (n < s.count - 1) { to = s.first + n; mirrored = s.both && (m.seed >> 16 & 1); break; } n -= s.count - 1; }
    }
  }
  if (to < 0 && (wrong || (left < 2 && !resting) || (m.looked > .10 && m.held > .20 && !(rests && resting)))) {
    m.looked = 0;
    // faster than anybody was recorded: it looks for the fastest, and takes longer steps
    double most = 0;
    for (int r = 0; r < kReels; ++r) if (cast & (Cast{1} << r)) most = std::max(most, l.most[r]);
    std::array<float, kMarks> q{};
    if (!first) q = l.marks[m.mirrored][static_cast<size_t>(m.moment)];
    const double far = std::hypot(wish.x[2], wish.z[2]), less = far > most && far > 0 ? most / far : 1;
    for (size_t s = 0; s < 3; ++s) {
      q[s * 3] = static_cast<float>(wish.x[s] * less * kW[s * 3]);
      q[s * 3 + 1] = static_cast<float>(wish.z[s] * less * kW[s * 3 + 1]);
      q[s * 3 + 2] = static_cast<float>(wish.turn[s] * kW[s * 3 + 2]);
    }
    float best = 1e9f;
    const float stay = wrong || (left < 2 && !resting) ? 1e9f : Cost(l.marks[m.mirrored][static_cast<size_t>(m.moment)], q, 1e9f) * .85f - .11f;
    best = stay;
    for (const Stretch& s : l.stretches) {
      if (!(cast & Only(s.reel))) continue;
      const float here = rests && l.still[s.reel] ? -.35f : 0; // it comes to rest in one that stands
      for (int side = 0; side < (s.both ? 2 : 1); ++side) for (int k = s.first; k < s.first + s.count - 12; ++k) {
        if (!first && side == static_cast<int>(m.mirrored) && std::abs(k - m.moment) < 14) continue;
        const auto& a = l.marks[side][static_cast<size_t>(k)];
        float more = here;
        for (int32_t b : m.been) if (b == k / kPiece) more += .12f; // not that again
        if (more >= best) continue;
        const float c = Cost(a, q, best - more) + more;
        if (c < best) { best = c; to = k; mirrored = side == 1; }
      }
    }
  }

  if (to >= 0) {
    const Frame a = At(to, 0, mirrored), b = At(to + 1, 0, mirrored);
    if (first) { m.now = a; m.rate = m.longer = 1; }
    else for (size_t k = 0; k < m.rest.size(); ++k) {
      const Spin d = SpinOf(m.now.turn[k] * Back(a.turn[k])), g = SpinOf(b.turn[k] * Back(a.turn[k]));
      m.rest[k] = d;
      m.restGoes[k] = {m.goes[k].x - g.x * kRate * m.rate, m.goes[k].y - g.y * kRate * m.rate, m.goes[k].z - g.z * kRate * m.rate};
    }
    if (!first) for (int k = 0; k < 3; ++k) { m.shiftRest[k] = m.now.shift[k] - a.shift[k]; m.shiftRestGoes[k] = m.shiftGoes[k] - (b.shift[k] - a.shift[k]) * kRate * m.rate; }
    m.moment = to;
    m.part = 0;
    m.mirrored = mirrored;
    m.back = false;
    m.held = 0;
    ++m.changes;
  }

  if (m.been[0] != m.moment / kPiece) { for (size_t k = 7; k > 0; --k) m.been[k] = m.been[k - 1]; m.been[0] = m.moment / kPiece; }

  // the recorded moment, and what is left of the difference to the last stretch
  Frame f = At(m.moment, m.part, m.mirrored);
  const double y = 2 * .6931 / .13, e = std::exp(-y * dt); // half of it is gone after .13 s
  const auto Fade = [&](double& x, double& v) { const double j = v + x * y; x = e * (x + j * dt); v = e * (v - j * y * dt); };
  for (size_t k = 0; k < m.rest.size(); ++k) {
    Spin &x = m.rest[k], &v = m.restGoes[k];
    Fade(x.x, v.x); Fade(x.y, v.y); Fade(x.z, v.z);
    f.turn[k] = TurnBy(x) * f.turn[k];
  }
  for (int k = 0; k < 3; ++k) { Fade(m.shiftRest[k], m.shiftRestGoes[k]); f.shift[k] += m.shiftRest[k]; }
  if (dt > 0 && !first) {
    for (size_t k = 0; k < m.goes.size(); ++k) { const Spin d = SpinOf(f.turn[k] * Back(m.now.turn[k])); m.goes[k] = {d.x / dt, d.y / dt, d.z / dt}; }
    for (int k = 0; k < 3; ++k) m.shiftGoes[k] = (f.shift[k] - m.now.shift[k]) / dt;
  }
  m.now = f;
  const uint8_t down = l.all[static_cast<size_t>(m.moment)].down;
  m.stands[m.mirrored ? 1 : 0] = down & 1;
  m.stands[m.mirrored ? 0 : 1] = down & 2;
}

} // namespace motion
} // namespace yr
