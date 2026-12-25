#include "Core/YRSea.h"

#include "Core/YRRng.h"

#include <algorithm>
#include <cmath>
#include <queue>

namespace yr {
namespace sea {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr int kAcross = 12;                      // flats along a side
constexpr double kCell = kSize / kAcross;
constexpr double kBank = 1.25, kGentle = 9.5;    // m from the edge of a flat to the bed, and at a ramp
constexpr double kRampHalf = 7.0;

double Smooth(double t) { t = std::max(0.0, std::min(1.0, t)); return t * t * (3 - 2 * t); }
double Mix(double a, double b, double t) { return a + (b - a) * t; }
int Wrap(int k, int n) { k %= n; return k < 0 ? k + n : k; }

P2 Turned(P2 v, double t) { const double c = std::cos(t), s = std::sin(t); return {v.x * c - v.z * s, v.x * s + v.z * c}; }
P2 Dir(double t) { return {std::cos(t), std::sin(t)}; }

} // namespace

double Noise(P2 p, int n, uint32_t seed) {
  const double x = p.x / kSize * n, z = p.z / kSize * n;
  const double fx = std::floor(x), fz = std::floor(z);
  const int i = static_cast<int>(fx), j = static_cast<int>(fz);
  const auto at = [&](int a, int b) { return Hash(static_cast<uint32_t>(Wrap(i + a, n)), static_cast<uint32_t>(Wrap(j + b, n)), seed) / 4294967296.0; };
  const double u = Smooth(x - fx), v = Smooth(z - fz);
  return Mix(Mix(at(0, 0), at(1, 0), u), Mix(at(0, 1), at(1, 1), u), v);
}

struct Border {
  int a = 0, b = 0;
  P2 mid, n, t;          // in the bent plane where the flats are cells: its middle, from a to b, and along it
  double t0 = 1e9, t1 = -1e9;
  double half = 3.2;     // of the bed
  struct Ramp { double at; bool ofA; };
  std::vector<Ramp> ramps;
  std::vector<double> taken; // by crossings
  double Long() const { return t1 - t0; }
};

struct Terrain {
  uint32_t seed = 0;
  std::vector<Border> borders;
  std::vector<int> of;   // which border two flats have, -1 for none
  P2 calm{-1e9, -1e9};   // round here the ground is level
};

namespace {

/** The plane where the flats are cells: that of the level, bent. */
P2 BentBy(uint32_t seed, P2 p) {
  return {p.x + 15 * (Noise(p, 15, seed + 1) - .5) + 5 * (Noise(p, 41, seed + 2) - .5), p.z + 15 * (Noise(p, 15, seed + 3) - .5) + 5 * (Noise(p, 41, seed + 4) - .5)};
}
/** The flat a place (in that plane) belongs to, and how far off (squared) those round it are. */
int NearestOf(const std::vector<Flat>& flats, P2 q, int* who, double* far) {
  const int i = static_cast<int>(std::floor(q.x / kCell)), j = static_cast<int>(std::floor(q.z / kCell));
  int best = 0;
  for (int k = 0; k < 25; ++k) {
    who[k] = Wrap(j + k / 5 - 2, kAcross) * kAcross + Wrap(i + k % 5 - 2, kAcross);
    const P2 d = To(q, flats[static_cast<size_t>(who[k])].at);
    far[k] = plan::Dot(d, d);
    if (far[k] < far[best]) best = k;
  }
  return best;
}
double OffWall(P2 p) { return std::fabs(Round(p.x - Level::WallX(p.z))); }

/** The height of the flats, the banks and the beds; `in`: where in a bank that is. */
double LandOf(const std::vector<Flat>& flats, const Terrain& lay, P2 p, Bank* in) {
  const uint32_t seed = lay.seed;
  const double flat = .03 + .20 * (Noise(p, 23, seed + 5) - .5) + .06 * (Noise(p, 90, seed + 6) - .5);
  const double shore = Smooth((OffWall(p) - 13) / 11);
  const double level = 1 - Smooth((plan::Length(To(lay.calm, p)) - 13) / 6);
  double deep = 0;
  if (shore > 0) {
    const P2 q = BentBy(seed, p);
    int who[25];
    double far[25];
    const int k = NearestOf(flats, q, who, far);
    const double wide = .8 + .45 * Noise(p, 34, seed + 7);
    const size_t n = flats.size();
    for (int m = 0; m < 25; ++m) {
      if (m == k || flats[static_cast<size_t>(who[m])].island == flats[static_cast<size_t>(who[k])].island) continue;
      const double d = (far[m] - far[k]) / (2 * kCell);
      const int at = lay.of[static_cast<size_t>(who[k]) * n + static_cast<size_t>(who[m])];
      const double half = (at < 0 ? 3.0 : lay.borders[static_cast<size_t>(at)].half) * wide;
      if (d > half + kGentle) continue;
      double bank = kBank, t = 0;
      if (at >= 0) {
        const Border& o = lay.borders[static_cast<size_t>(at)];
        t = plan::Dot(To(o.mid, q), o.t);
        for (const Border::Ramp& g : o.ramps) {
          if (g.ofA != (who[k] == o.a)) continue;
          bank = std::max(bank, Mix(kBank, kGentle, Smooth((1 - std::fabs(t - g.at) / kRampHalf) * 1.9)));
        }
      }
      const double down = (half + bank - d) / bank, down1 = Smooth(down);
      if (down1 <= deep) continue;
      deep = down1;
      if (in && down < 1) *in = {t, down, at < 0 ? 0 : 2 * at + (who[k] == lay.borders[static_cast<size_t>(at)].a)};
      else if (in) in->who = -1;
    }
  }
  const double bed = -kDeep + .34 * (Noise(p, 52, seed + 8) - .5) + .12 * (Noise(p, 140, seed + 9) - .5);
  return Mix(Mix(flat, .05, level), bed, deep * shore);
}
/** The top of a dam's stones at a place, or far below. */
double DamOf(const Crossing& c, uint32_t seed, P2 at) {
  const P2 d = To(c.at, at), e = Dir(c.turn);
  const double along = plan::Dot(d, e), across = std::fabs(plan::Cross(e, d));
  if (std::fabs(along) > c.span / 2 + .5 || across > 3) return -99;
  return Mix(-.20 + .10 * (Noise(at, 300, seed + 10) - .5), -kDeep - .3, Smooth((across - 1.0) / 1.7));
}

struct Maker {
  Level& L;
  Rng r;
  uint32_t seed;
  const std::function<void(int, const std::function<void(int)>&)>& each;
  Terrain lay;
  std::vector<Border>& borders = lay.borders;
  std::vector<int>& of = lay.of;
  P2& calm = lay.calm;

  Maker(Level& l, uint32_t s, const std::function<void(int, const std::function<void(int)>&)>& e) : L(l), r(Hash(s, 9, 900)), seed(s), each(e) { lay.seed = s; }

  // ---------------------------------------------------------------- flats and channels
  P2 Bent(P2 p) const { return BentBy(seed, p); }
  P2 Unbent(P2 q) const { P2 p = q; for (int k = 0; k < 12; ++k) { const P2 o = Bent(p); p = p + (q - o); } return p; }
  int Number(int i, int j) const { return Wrap(j, kAcross) * kAcross + Wrap(i, kAcross); }
  int Nearest(P2 q, int* who, double* far) const { return NearestOf(L.flats, q, who, far); }
  void Flats() {
    L.flats.clear();
    for (int j = 0; j < kAcross; ++j)
      for (int i = 0; i < kAcross; ++i) {
        const double a = r.Range(-.34, .34), b = r.Range(-.34, .34);
        L.flats.push_back({{(i + .5 + a) * kCell, (j + .5 + b) * kCell}, 0});
      }
  }
  void Borders() {
    const size_t n = L.flats.size();
    borders.clear();
    of.assign(n * n, -1);
    int who[25];
    double far[25];
    for (double z = 1.25; z < kSize; z += 2.5)
      for (double x = 1.25; x < kSize; x += 2.5) {
        const int k = Nearest({x, z}, who, far);
        for (int m = 0; m < 25; ++m) {
          if (m == k || (far[m] - far[k]) / (2 * kCell) > 1.5) continue;
          const int a = std::min(who[k], who[m]), b = std::max(who[k], who[m]);
          if (a == b) continue;
          int& at = of[static_cast<size_t>(a) * n + static_cast<size_t>(b)];
          if (at < 0) {
            at = static_cast<int>(borders.size());
            Border o;
            o.a = a;
            o.b = b;
            const P2 d = To(L.flats[static_cast<size_t>(a)].at, L.flats[static_cast<size_t>(b)].at);
            o.mid = L.flats[static_cast<size_t>(a)].at + d * .5;
            o.n = plan::Unit(d);
            o.t = plan::Left(o.n);
            borders.push_back(o);
          }
          Border& o = borders[static_cast<size_t>(at)];
          const double t = plan::Dot(To(o.mid, {x, z}), o.t);
          o.t0 = std::min(o.t0, t);
          o.t1 = std::max(o.t1, t);
        }
      }
    for (Border& o : borders) o.half = r.Range(2.6, 4.6);
    for (const Border& o : borders) of[static_cast<size_t>(o.b) * n + static_cast<size_t>(o.a)] = of[static_cast<size_t>(o.a) * n + static_cast<size_t>(o.b)];
  }
  /** Some flats have grown together. */
  void Islands() {
    const int n = static_cast<int>(L.flats.size());
    std::vector<int> root(static_cast<size_t>(n)), size(static_cast<size_t>(n), 1);
    for (int k = 0; k < n; ++k) root[static_cast<size_t>(k)] = k;
    const std::function<int(int)> top = [&](int k) { while (root[static_cast<size_t>(k)] != k) k = root[static_cast<size_t>(k)]; return k; };
    std::vector<int> order;
    for (size_t k = 0; k < borders.size(); ++k) order.push_back(static_cast<int>(k));
    for (size_t k = order.size(); k > 1; --k) std::swap(order[k - 1], order[static_cast<size_t>(r.Int(static_cast<int>(k)))]);
    for (int k : order) {
      const Border& o = borders[static_cast<size_t>(k)];
      if (o.a == L.outFlat || o.b == L.outFlat || o.Long() < 14 || !r.Chance(.42)) continue;
      const int a = top(o.a), b = top(o.b);
      if (a == b || size[static_cast<size_t>(a)] + size[static_cast<size_t>(b)] > 4) continue;
      root[static_cast<size_t>(b)] = a;
      size[static_cast<size_t>(a)] += size[static_cast<size_t>(b)];
    }
    std::vector<int> name(static_cast<size_t>(n), -1);
    L.islands = 0;
    for (int k = 0; k < n; ++k) {
      int& m = name[static_cast<size_t>(top(k))];
      if (m < 0) m = L.islands++;
      L.flats[static_cast<size_t>(k)].island = m;
    }
  }
  int IslandOf(int flat) const { return L.flats[static_cast<size_t>(flat)].island; }
  bool Parts(const Border& o) const { return IslandOf(o.a) != IslandOf(o.b); }
  static double FromWall(P2 p) { return OffWall(p); }

  void Heights() {
    L.high.assign(static_cast<size_t>(kGrid) * kGrid, 0);
    each(kGrid / 8, [&](int band) {
      for (int j = band * 8; j < band * 8 + 8; ++j)
        for (int i = 0; i < kGrid; ++i) L.high[static_cast<size_t>(j) * kGrid + static_cast<size_t>(i)] = static_cast<float>(LandOf(L.flats, lay, {i * kSize / kGrid, j * kSize / kGrid}, nullptr));
    });
    for (const Crossing& c : L.crossings) if (c.how == Over::Dam) Dam(c);
  }
  /** Stones heaped up from bank to bank. */
  void Dam(const Crossing& c) {
    const double reach = c.span / 2 + 3;
    for (double x = -reach - 4; x <= reach + 4; x += .5)
      for (double z = -reach - 4; z <= reach + 4; z += .5) {
        const P2 at = In({std::floor((c.at.x + x) * 2) / 2, std::floor((c.at.z + z) * 2) / 2});
        float& h = L.high[static_cast<size_t>(Wrap(static_cast<int>(at.z * 2 + .5), kGrid)) * kGrid + static_cast<size_t>(Wrap(static_cast<int>(at.x * 2 + .5), kGrid))];
        h = std::max(h, static_cast<float>(DamOf(c, seed, at)));
      }
  }

  // ---------------------------------------------------------------- ways up and ways over
  P2 On(const Border& o, double t) const { return o.mid + o.t * t; }
  bool FreeAt(const Border& o, double t, double apart) const {
    for (double q : o.taken) if (std::fabs(q - t) < apart) return false;
    return true;
  }
  bool AddRamp(Border& o, bool ofA, double t) {
    if (IslandOf(ofA ? o.a : o.b) == IslandOf(L.outFlat)) return false;
    for (const Border::Ramp& g : o.ramps) if (g.ofA == ofA && std::fabs(g.at - t) < 9) return false;
    if (!FreeAt(o, t, 10.5)) return false;
    o.ramps.push_back({t, ofA});
    return true;
  }
  void Ramps() {
    for (int island = 0; island < L.islands; ++island) {
      if (island == IslandOf(L.outFlat)) continue;
      std::vector<int> mine;
      int cells = 0;
      for (const Flat& f : L.flats) cells += f.island == island;
      for (size_t k = 0; k < borders.size(); ++k) {
        const Border& o = borders[k];
        if (Parts(o) && (IslandOf(o.a) == island || IslandOf(o.b) == island) && o.Long() > 16 && FromWall(Unbent(o.mid)) > 26) mine.push_back(static_cast<int>(k));
      }
      if (mine.empty()) continue;
      int put = 0;
      for (int k = 0; k < 40 && put < cells + 1; ++k) {
        Border& o = borders[static_cast<size_t>(mine[static_cast<size_t>(r.Int(static_cast<int>(mine.size())))])];
        const double t = r.Range(o.t0 + 6, o.t1 - 6);
        put += AddRamp(o, IslandOf(o.a) == island, t);
      }
    }
  }
  /** Where a channel can be crossed square on at `t` of a border. */
  bool Span(const Border& o, double t, Crossing& c) const {
    const P2 m = Unbent(On(o, t));
    if (FromWall(m) < 30) return false;
    if (L.High(m.x, m.z) > -kDeep + .6) return false;
    // which way is the shortest over it
    double best = 1e9;
    for (int k = -4; k <= 4; ++k) {
      const P2 n = Turned(o.n, k * .11);
      double go[2];
      bool ok = true;
      for (int s = 0; s < 2 && ok; ++s) {
        double w = 0;
        while (w < 11 && L.High(m.x + n.x * (s ? w : -w), m.z + n.z * (s ? w : -w)) < -.10) w += .1;
        go[s] = w;
        ok = w < 11;
        for (double q = w; ok && q < w + 4; q += .5) ok = L.High(m.x + n.x * (s ? q : -q), m.z + n.z * (s ? q : -q)) > -.25;
      }
      if (!ok || go[0] + go[1] >= best) continue;
      best = go[0] + go[1];
      c.a = m - n * (go[0] + .15);
      c.b = m + n * (go[1] + .15);
      c.turn = std::atan2(n.z, n.x);
    }
    if (best > 17) return false;
    c.at = (c.a + c.b) * .5;
    c.span = plan::Length(c.b - c.a);
    return true;
  }
  bool Afloat(Crossing& c) const { // room for a barge on the bed?
    const P2 e = Dir(c.turn), s = plan::Left(e);
    double bed = -9;
    for (double q = -1.5; q <= 1.5; q += .5) for (double v = -1.5; v <= 1.5; v += .75) bed = std::max(bed, L.High(c.at.x + e.x * q + s.x * v, c.at.z + e.z * q + s.z * v));
    double half[2];
    for (int k = 0; k < 2; ++k) {
      double q = 1;
      for (bool in = true; in && q < 9; q += in ? .1 : 0) for (double v = -1.6; v <= 1.6; v += .8) { const P2 p = c.at + e * (k ? q : -q) + s * v; in = in && L.High(p.x, p.z) < bed + .42; }
      half[k] = q;
    }
    c.hull = 2 * std::min(half[0], half[1]) - .3;
    c.hull = std::min(c.hull, c.span - 1.6);
    c.lie = bed - .06;
    return c.hull > 4.6;
  }
  bool Cross(Border& o, Over how) {
    for (int k = 0; k < 14; ++k) {
      const double t = r.Range(o.t0 + 5, o.t1 - 5);
      bool ok = FreeAt(o, t, 9);
      for (const Border::Ramp& g : o.ramps) ok = ok && std::fabs(g.at - t) > 10.5;
      Crossing c;
      if (!ok || !Span(o, t, c)) continue;
      for (const Crossing& q : L.crossings) ok = ok && Apart(q.at, c.at) > 14;
      if (!ok) continue;
      c.how = how;
      if (how == Over::Barge && !Afloat(c)) continue;
      if (how == Over::Barge) c.lean = (r.Chance(.5) ? 1 : -1) * r.Range(.02, .09);
      c.look = static_cast<uint32_t>(r.Int(1 << 20));
      c.at = In(c.at);
      const P2 d = Dir(c.turn) * (c.span / 2);
      c.a = c.at - d;
      c.b = c.at + d;
      o.taken.push_back(t);
      L.crossings.push_back(c);
      return true;
    }
    return false;
  }
  Over How() { const double q = r(); return q < .5 ? Over::Barge : q < .8 ? Over::Bridge : Over::Dam; }
  void Crossings() {
    std::vector<int> root(static_cast<size_t>(L.islands)), ways(static_cast<size_t>(L.islands), 0);
    for (size_t k = 0; k < root.size(); ++k) root[k] = static_cast<int>(k);
    const auto top = [&](int k) { while (root[static_cast<size_t>(k)] != k) k = root[static_cast<size_t>(k)]; return k; };
    std::vector<int> order;
    for (size_t k = 0; k < borders.size(); ++k) if (Parts(borders[k]) && borders[k].Long() > 15) order.push_back(static_cast<int>(k));
    for (size_t k = order.size(); k > 1; --k) std::swap(order[k - 1], order[static_cast<size_t>(r.Int(static_cast<int>(k)))]);
    const int out = IslandOf(L.outFlat);
    // those of the shore hang together without any
    int shore = -1;
    for (size_t k = 0; k < L.flats.size(); ++k) if (FromWall(Unbent(L.flats[k].at)) < 40) { const int i = L.flats[k].island; if (shore < 0) shore = top(i); else root[static_cast<size_t>(top(i))] = shore; }
    for (int round = 0; round < 2; ++round)
      for (int k : order) {
        Border& o = borders[static_cast<size_t>(k)];
        const int a = IslandOf(o.a), b = IslandOf(o.b);
        const bool last = a == out || b == out;
        if (last && ways[static_cast<size_t>(out)] >= 2) continue;
        const bool joins = top(a) != top(b);
        if (!joins && !last && (round == 0 || (std::min(ways[static_cast<size_t>(a)], ways[static_cast<size_t>(b)]) >= 2 && !r.Chance(.12)))) continue;
        if (!Cross(o, last ? Over::Barge : How())) continue;
        root[static_cast<size_t>(top(a))] = top(b);
        ++ways[static_cast<size_t>(a)];
        ++ways[static_cast<size_t>(b)];
      }
  }

  // ---------------------------------------------------------------- nobody is caught
  /** Without water: everything one can slide into can be left again. With it: every island can be reached. */
  bool Mend() {
    for (int round = 0; round < 9; ++round) {
      const WalkMap low(L, false);
      const size_t start = WalkMap::Cell({Level::WallX(L.startZ), L.startZ}) + WalkMap::kCells;
      const std::vector<uint8_t> in = low.Reached(start, true), back = low.Reached(start, true, true);
      std::vector<uint8_t> seen(WalkMap::kCells, 0);
      int added = 0, lost = 0;
      for (size_t c = 0; c < WalkMap::kCells; ++c) {
        if (!in[c] || back[c] || seen[c]) continue;
        // all of this trap
        std::vector<size_t> all{c};
        seen[c] = 1;
        for (size_t k = 0; k < all.size(); ++k) low.Next(all[k], 1, [&](size_t d, double) { if (d < WalkMap::kCells && in[d] && !back[d] && !seen[d]) { seen[d] = 1; all.push_back(d); } });
        if (all.size() < 7) continue; // a dent in a bank: one slides on
        ++lost;
        for (int k = 0; k < 60; ++k) {
          const P2 q = Bent(WalkMap::Middle(all[static_cast<size_t>(r.Int(static_cast<int>(all.size())))]));
          int who[25];
          double far[25];
          const int n = Nearest(q, who, far);
          int other = -1;
          for (int m = 0; m < 25; ++m) if (m != n && IslandOf(who[m]) != IslandOf(who[n]) && (other < 0 || far[m] < far[other])) other = m;
          if (other < 0) continue;
          const int at = of[static_cast<size_t>(who[n]) * L.flats.size() + static_cast<size_t>(who[other])];
          if (at < 0) continue;
          Border& o = borders[static_cast<size_t>(at)];
          const double t = plan::Dot(To(o.mid, q), o.t);
          const bool ofA = r.Chance(.5);
          if (AddRamp(o, ofA, t) || AddRamp(o, !ofA, t)) { ++added; break; }
        }
      }
      if (added) { Heights(); continue; }
      if (lost) return false;
      const WalkMap full(L, true);
      const std::vector<uint8_t> dry = full.Reached(start, false);
      std::vector<int> cells(static_cast<size_t>(L.islands), 0), there(static_cast<size_t>(L.islands), 0);
      for (size_t c = 0; c < WalkMap::kCells; ++c) {
        if (!full.Open(c)) continue;
        int who[25];
        double far[25];
        const size_t i = static_cast<size_t>(IslandOf(who[Nearest(Bent(WalkMap::Middle(c)), who, far)]));
        ++cells[i];
        there[i] += dry[c];
      }
      for (int i = 0; i < L.islands; ++i) {
        if (there[static_cast<size_t>(i)] * 10 > cells[static_cast<size_t>(i)] * 9) continue;
        // another way to it
        bool done = false;
        for (int k = 0; k < 60 && !done; ++k) {
          Border& o = borders[static_cast<size_t>(r.Int(static_cast<int>(borders.size())))];
          if (Parts(o) && o.Long() > 13 && (IslandOf(o.a) == i || IslandOf(o.b) == i) && IslandOf(o.a) != IslandOf(L.outFlat) && IslandOf(o.b) != IslandOf(L.outFlat)) done = Cross(o, r.Chance(.5) ? Over::Barge : Over::Bridge);
        }
        if (!done) return false;
        ++added;
      }
      if (!added) return true;
      Heights();
    }
    return false;
  }

  // ---------------------------------------------------------------- the breakwater, the way out, ships
  void Wall() {
    L.steps.clear();
    L.startZ = r.Range(40, 560);
    const int n = 10;
    const double from = r.Range(0, kSize);
    for (int k = 0; k < n; ++k) {
      double z = from + (k + r.Range(.15, .85)) * kSize / n;
      if (std::fabs(Round(z - L.startZ)) < 14) z += 26;
      z = In({0, z}).z;
      Steps s;
      s.side = k % 2 ? 1 : -1;
      s.way = r.Chance(.5) ? 1 : -1;
      const double t = Level::WallTurn(z);
      const P2 e = Dir(t), east{e.z, -e.x}; // the wall runs along +z
      s.top = P2{Level::WallX(z), z} + east * (s.side * (kWallHalf + kStepsWide / 2));
      L.steps.push_back(s);
    }
  }
  /** Level enough for something `half` long and wide? */
  bool Firm(P2 p, double half, double least = -.25) const {
    for (double x = -half; x <= half; x += half / 4) for (double z = -half; z <= half; z += half / 4) if (L.High(p.x + x, p.z + z) < least) return false;
    return true;
  }
  P2 FootOf(const Steps& s) const {
    const double t = Level::WallTurn(s.top.z);
    return s.top + Dir(t) * (s.way * (.5 + kWallSteps * kStepLong + .8));
  }
  bool FarFromAll(P2 p, double apart) const {
    for (const Ship& s : L.ships) if (Apart(s.at, p) < apart) return false;
    return true;
  }
  static P2 Beside(const Ship& s, double out) { // at its lower side, amidships
    const P2 right = plan::Left(Dir(s.turn));
    return s.at + right * ((s.roll > 0 ? 1 : -1) * (kShipWide / 2 * s.size + out)) + Dir(s.turn) * -1.5;
  }
  void Stranded() { // the ships where the other trails begin
    std::vector<int> order;
    for (size_t k = 0; k < L.flats.size(); ++k) order.push_back(static_cast<int>(k));
    for (size_t k = order.size(); k > 1; --k) std::swap(order[k - 1], order[static_cast<size_t>(r.Int(static_cast<int>(k)))]);
    size_t count = 0;
    for (int k : order) {
      if (count == L.steps.size() - 1) break;
      if (k == L.outFlat) continue;
      const P2 p = In(Unbent(L.flats[static_cast<size_t>(k)].at));
      const double far = FromWall(p);
      if (far < 62 || far > 240 || !Firm(p, 8) || !FarFromAll(p, 62) || Apart(p, L.out.at) < 70) continue;
      L.ships.push_back(One(p, r.Range(-kPi, kPi), false));
      ++count;
    }
  }
  Ship One(P2 p, double turn, bool floats) {
    Ship s;
    s.at = p;
    s.turn = turn;
    s.size = r.Range(.86, 1.1);
    const double roll = floats ? r.Range(.10, .20) : r.Range(.26, .46);
    s.roll = r.Chance(.5) ? roll : -roll;
    s.floats = floats;
    s.look = static_cast<uint32_t>(r.Int(1 << 20));
    s.lie = L.High(p.x, p.z) - .35;
    return s;
  }
  void Adrift() { // and some that lie in the channels until there is water
    int put = 0;
    for (int k = 0; k < 900 && put < 9; ++k) {
      Border& o = borders[static_cast<size_t>(r.Int(static_cast<int>(borders.size())))];
      if (!Parts(o) || o.Long() < 26 || o.half < 3.5 || IslandOf(o.a) == IslandOf(L.outFlat) || IslandOf(o.b) == IslandOf(L.outFlat)) continue;
      const double t = r.Range(o.t0 + 10, o.t1 - 10);
      bool ok = FreeAt(o, t, 16);
      for (const Border::Ramp& g : o.ramps) ok = ok && std::fabs(g.at - t) > 13;
      const P2 p = In(Unbent(On(o, t)));
      if (!ok || FromWall(p) < 45 || !FarFromAll(p, 55)) continue;
      const double turn = std::atan2(o.t.z, o.t.x);
      const P2 e = Dir(turn), s = plan::Left(e);
      for (double u = -7.5; ok && u <= 7.5; u += 1.5) for (double v = -2.5; ok && v <= 2.5; v += 1.25) { const P2 q = p + e * u + s * v; ok = L.High(q.x, q.z) < -2.0; }
      if (!ok) continue;
      L.ships.push_back(One(p, turn + (r.Chance(.5) ? kPi : 0), true));
      o.taken.push_back(t);
      ++put;
    }
  }

  // ---------------------------------------------------------------- trails
  /** Round off a way made of squares; where it goes over planks, and where a corner cut would lead over a bank, it stays as it is. */
  std::vector<P2> Rounded(const std::vector<size_t>& cells) const {
    std::vector<P2> way;
    std::vector<bool> planks;
    for (size_t c : cells) {
      const P2 p = WalkMap::Middle(c % WalkMap::kCells);
      way.push_back(way.empty() ? p : way.back() + To(In(way.back()), p));
      planks.push_back(c >= WalkMap::kCells);
    }
    for (int round = 0; round < 3; ++round) {
      std::vector<P2> next = way;
      for (size_t k = 2; k + 2 < way.size(); ++k) if (!planks[k]) next[k] = (way[k - 2] + way[k - 1] + way[k] + way[k + 1] + way[k + 2]) * .2;
      way.swap(next);
    }
    const auto steep = [&](P2 p) { return plan::Length(L.Rise(p.x, p.z)) > kSteep * .8; };
    std::vector<P2> as = way;
    for (size_t k = 1; k + 1 < way.size(); ++k) {
      if (planks[k]) continue;
      const P2 mine = way[k] + To(In(way[k]), WalkMap::Middle(cells[k] % WalkMap::kCells));
      if ((steep(way[k]) || steep((way[k - 1] + way[k]) * .5) || steep((way[k + 1] + way[k]) * .5)) && !steep(mine)) as[k] = mine;
    }
    return as;
  }
  struct Gait { double stride, apart, size, heel, toe, out; bool limps; };
  void Lay(Trail& t, const Gait& g, size_t from, bool leftFirst) {
    // toes to the breakwater, whichever way it was walked
    double due = from ? g.stride : .2;
    bool left = leftFirst;
    for (size_t k = std::max<size_t>(1, from); k < t.way.size(); ++k) {
      P2 a = t.way[k - 1];
      const P2 b = t.way[k];
      double l = plan::Length(b - a);
      while (l >= due && l > 1e-9) {
        const P2 e = plan::Unit(b - a);
        a = a + e * due;
        l -= due;
        due = g.stride * r.Range(.9, 1.1) * (g.limps && left ? .7 : 1);
        Print p;
        const P2 side = plan::Left(e) * ((left ? 1 : -1) * g.apart / 2 * r.Range(.8, 1.2));
        p.at = In(a + side);
        const P2 toes = e * -1.0;
        p.turn = std::atan2(-toes.x, -toes.z) + (left ? 1 : -1) * g.out + r.Range(-.05, .05);
        p.left = left;
        p.size = static_cast<float>(g.size);
        p.heel = static_cast<float>(g.heel * r.Range(.9, 1.1) * (g.limps && left ? .5 : 1));
        p.toe = static_cast<float>(g.toe * r.Range(.9, 1.1) * (g.limps && left ? .5 : 1));
        p.y = FloorAt(p.at);
        t.prints.push_back(p);
        left = !left;
      }
      due -= l;
    }
  }
  std::vector<Upright> planks_;
  double FloorAt(P2 p) const {
    double y = L.High(p.x, p.z);
    for (const Crossing& c : L.crossings) {
      if (c.how == Over::Dam || Apart(c.at, p) > c.span / 2 + 2) continue;
      const P2 d = To(c.at, p), e = Dir(c.turn);
      const double u = std::fabs(plan::Dot(d, e)), v = std::fabs(plan::Cross(e, d));
      if (u < c.span / 2 + .8 && v < (c.how == Over::Bridge ? kBridgeHalf : u < c.hull / 2 ? kBargeHalf : kStageHalf)) y = c.how == Over::Barge && u < c.hull / 2 ? -100 : std::max(y, kDeck); // on a barge none are left
    }
    return y;
  }
  bool Trails() {
    L.trails.clear();
    // the one that went out: from steps some way off the start, past a ship, to the last of the water
    std::vector<float> dear(WalkMap::kCells * 2, 0);
    for (size_t c = 0; c < WalkMap::kCells; ++c) dear[c] = static_cast<float>(1.6 * Noise(WalkMap::Middle(c), 44, seed + 11)); // nobody walks quite straight
    each(WalkMap::kSide, [&](int j) { // nor along the edge of a bank
      for (int i = 0; i < WalkMap::kSide; ++i) {
        const P2 p{i + .5, j + .5};
        double most = 0;
        for (int k = 0; k < 8; ++k) { const P2 q = p + Dir(k * kPi / 4) * 1.1; most = std::max(most, plan::Length(L.Rise(q.x, q.z))); }
        if (most > kSteep * .8) dear[static_cast<size_t>(j) * WalkMap::kSide + static_cast<size_t>(i)] += 4;
      }
    });
    for (double z = 0; z < kSize; z += .5) for (double x = -2; x <= 2; ++x) dear[WalkMap::Cell({Level::WallX(z) + x, z}) + WalkMap::kCells] = 60;
    const auto avoid = [&](const std::vector<size_t>& way) {
      for (size_t c : way) {
        const P2 p = WalkMap::Middle(c % WalkMap::kCells);
        for (double x = -3; x <= 3; ++x) for (double z = -3; z <= 3; ++z) { float& d = dear[WalkMap::Cell(In(p + P2{x, z}))]; d = std::max(d, static_cast<float>(7 - 1.5 * std::hypot(x, z))); }
      }
    };
    const double side = Round(L.out.at.x - Level::WallX(L.out.at.z)) > 0 ? 1 : -1;
    int first = -1;
    double best = 1e9;
    for (size_t k = 0; k < L.steps.size(); ++k) {
      if (L.steps[k].side != side || std::fabs(Round(L.steps[k].top.z - L.startZ)) < 90) continue;
      const double d = std::fabs(std::fabs(Round(L.steps[k].top.z - L.out.at.z)) - 95);
      if (d < best) { best = d; first = static_cast<int>(k); }
    }
    if (first < 0) return false;
    // a flat about half way for the ship
    const P2 foot = In(FootOf(L.steps[static_cast<size_t>(first)])), whole = To(foot, L.out.at);
    std::vector<std::pair<double, int>> halves;
    for (size_t k = 0; k < L.flats.size(); ++k) {
      const P2 p = In(Unbent(L.flats[k].at));
      if (static_cast<int>(k) == L.outFlat || !Firm(p, 8.5) || !FarFromAll(p, 34)) continue;
      const double d = plan::Length(To(foot + whole * .5, p));
      if (d < 90 && Apart(p, L.out.at) > 75 && Apart(p, foot) > 75) halves.push_back({d, static_cast<int>(k)});
    }
    std::sort(halves.begin(), halves.end());
    std::vector<size_t> way, on;
    bool laid = false;
    for (size_t k = 0; k < halves.size() && k < 6 && !laid; ++k) laid = Right(first, foot, In(Unbent(L.flats[static_cast<size_t>(halves[k].second)].at)), dear, way, on);
    if (!laid) return false;
    const Trail& t = L.trails[0];
    avoid(way);
    avoid(on);
    // the others, each from a ship
    const WalkMap low(L, false);
    std::vector<int> open;
    for (size_t k = 0; k < L.ships.size(); ++k) if (static_cast<int>(k) != t.ship && !L.ships[k].floats) open.push_back(static_cast<int>(k));
    static const Gait kGaits[] = {{.74, .22, 1, .9, 1, .10, false}, {.68, .20, .90, .8, .9, .06, false}, {1.12, .16, 1.04, .7, 1.4, .03, false}, {.62, .24, 1.08, 1.0, 1.0, .20, true}, {.78, .24, 1.10, 1.1, 1.1, .16, false}, {.52, .17, .74, .8, .8, .05, false}, {.71, .28, 1, 1.0, .9, .24, false}, {.66, .20, .95, .9, 1.0, .08, false}, {.80, .20, 1.05, .8, 1.1, .02, false}};
    int gait = r.Int(9);
    for (size_t k = 0; k < L.steps.size(); ++k) {
      if (static_cast<int>(k) == first || open.empty()) continue;
      const P2 f = In(FootOf(L.steps[k]));
      std::vector<std::pair<double, int>> near;
      for (int q : open) {
        const P2 d = To(f, L.ships[static_cast<size_t>(q)].at);
        near.push_back({plan::Length(d) + (d.x * L.steps[k].side < 0 ? 220 : 0), q}); // on its own side of the breakwater, if there is one
      }
      std::sort(near.begin(), near.end());
      Trail o;
      o.stair = L.steps[k].top;
      std::vector<size_t> w;
      for (size_t q = 0; q < near.size() && q < 3 && w.size() < 40; ++q) { o.ship = near[q].second; w = low.Way(WalkMap::Cell(f), WalkMap::Cell(In(Beside(L.ships[static_cast<size_t>(o.ship)], 1.2))), &dear); }
      if (w.size() < 40) continue; // steps that nobody used
      const Ship& from = L.ships[static_cast<size_t>(o.ship)];
      open.erase(std::find(open.begin(), open.end(), o.ship));
      o.way = Rounded(w);
      o.way.push_back(o.way.back() + To(In(o.way.back()), In(Beside(from, .7))));
      Lay(o, kGaits[(gait++) % 9], 0, r.Chance(.5));
      o.bump = -1;
      avoid(w);
      L.trails.push_back(o);
    }
    return L.trails.size() >= 8;
  }
  /** The trail that was walked backwards: from `foot` against a ship at `at`, round it, and on to the way out. */
  bool Right(int first, P2 foot, P2 at, const std::vector<float>& dear, std::vector<size_t>& way, std::vector<size_t>& on) {
    Trail t;
    t.stair = L.steps[static_cast<size_t>(first)].top;
    t.backward = true;
    P2 come;
    {
      const WalkMap low(L, false);
      way = low.Way(WalkMap::Cell(foot), WalkMap::Cell(at), &dear);
      if (way.size() < 60) return false;
      come = plan::Unit(To(WalkMap::Middle(way[way.size() - 14] % WalkMap::kCells), at));
    }
    // it lies across the way they came, and they walked into its side with their back
    Ship s = One(at, std::atan2(come.z, come.x) + kPi / 2, false);
    s.size = 1;
    const P2 right = plan::Left(Dir(s.turn));
    s.roll = -std::fabs(s.roll) * (plan::Dot(right, come) > 0 ? -1 : 1); // fallen over away from them
    L.ships.push_back(s);
    t.ship = static_cast<int>(L.ships.size()) - 1;
    const Entrance was = L.out;
    const auto undo = [&] { L.ships.pop_back(); L.out = was; return false; };
    const P2 touch = at - come * (kShipWide / 2 + .55);
    while (!way.empty() && (plan::Dot(To(touch, WalkMap::Middle(way.back() % WalkMap::kCells)), come) > -1.2)) way.pop_back();
    std::vector<P2> line = Rounded(way);
    line.push_back(line.back() + To(In(line.back()), touch + come * .1));
    const size_t knock = line.size();
    // along it, round its bow or its stern, and on, dry-shod as it then was
    {
      const WalkMap full(L, true);
      const std::vector<uint8_t> dry = full.Reached(WalkMap::Cell(foot), false);
      std::vector<float> clear = dear; // with some room between them and its side
      std::vector<Upright> hull;
      ShipSolids(s, s.lie, hull);
      for (double x = -12; x <= 12; ++x) for (double z = -12; z <= 12; ++z) {
        const size_t at_ = WalkMap::Cell(In(at + P2{x, z}));
        const P2 q = at + To(at, WalkMap::Middle(at_));
        double gap = 9;
        for (const Upright& u : hull) gap = std::min(gap, foot::Apart(u, q.x, q.z));
        if (gap < 1.4) clear[at_] += 8;
      }
      size_t to = 0;
      double least = 1e9;
      const Crossing* last = nullptr;
      for (const Crossing& c : L.crossings) {
        for (int e = 0; e < 2; ++e) {
          const P2 mine = In(e ? c.b : c.a), out = To(mine, L.out.at);
          if (plan::Length(out) > 45 || IslandAt(mine) != IslandOf(L.outFlat)) continue;
          const std::vector<size_t> w = full.Way(WalkMap::Cell(In(touch - come * .8)), WalkMap::Cell(In(mine + plan::Unit(out) * 2)), &clear);
          if (!w.empty() && static_cast<double>(w.size()) < least) { least = static_cast<double>(w.size()); on = w; to = w.back(); last = &c; }
        }
      }
      if (!last || !dry[to % WalkMap::kCells]) return undo();
      L.out.turn = 0;
      const P2 landed = WalkMap::Middle(to % WalkMap::kCells);
      const P2 in = plan::Unit(To(landed, L.out.at));
      L.out.turn = std::atan2(in.z, in.x);
      L.out.at = In(L.out.at - in * 5.5); // its front; the shaft lies under the middle of the flat
      L.out.y = L.High(L.out.at.x, L.out.at.z);
    }
    const std::vector<P2> rest = Rounded(on);
    for (const P2& p : rest) line.push_back(line.back() + To(In(line.back()), p));
    line.push_back(line.back() + To(In(line.back()), In(L.out.at - Dir(L.out.turn) * 1.0)));
    line.push_back(line.back() + To(In(line.back()), L.out.at));
    t.way = line;
    const Gait back{.43, .30, 1, 1.75, .45, .16, false};
    {
      Trail a = t;
      a.way.assign(line.begin(), line.begin() + static_cast<long>(knock));
      Lay(a, back, 0, true);
      t.prints = a.prints;
      t.bump = static_cast<int>(t.prints.size()) - 1;
      for (int k = 0; k < 7; ++k) { // feeling along it with their heels
        Print p = t.prints[static_cast<size_t>(t.bump)];
        const double u = r.Range(-.7, .7), v = r.Range(-.25, .05);
        p.at = In(touch + Dir(s.turn) * u + come * v);
        p.turn += r.Range(-.5, .5);
        p.left = k % 2 == 0;
        p.y = FloorAt(p.at);
        t.prints.push_back(p);
      }
      Trail b = t;
      b.way.assign(line.begin() + static_cast<long>(knock) - 1, line.end());
      b.prints.clear();
      Lay(b, back, 0, false);
      t.prints.insert(t.prints.end(), b.prints.begin(), b.prints.end());
    }
    if (t.prints.size() > 1500) return undo(); // further than anyone would follow
    L.trails.push_back(t);
    return true;
  }
  int IslandAt(P2 p) const {
    int who[25];
    double far[25];
    return IslandOf(who[Nearest(Bent(p), who, far)]);
  }

  // ---------------------------------------------------------------- what else was left here
  void Things() {
    std::vector<uint8_t> busy(WalkMap::kCells, 0);
    const auto keep = [&](P2 p, double rad) { for (double x = -rad; x <= rad; ++x) for (double z = -rad; z <= rad; ++z) if (std::hypot(x, z) <= rad) busy[WalkMap::Cell(In(p + P2{x, z}))] = 1; };
    for (const Trail& t : L.trails) for (const Print& p : t.prints) keep(p.at, 2);
    for (const Crossing& c : L.crossings) { keep(c.at, c.span / 2 + 1); keep(c.a, 4); keep(c.b, 4); }
    for (const Ship& s : L.ships) keep(s.at, 11);
    for (const Steps& s : L.steps) keep(FootOf(s), 4);
    for (const Border& o : borders) for (const Border::Ramp& g : o.ramps) keep(Unbent(On(o, g.at) + o.n * (g.ofA ? -7.0 : 7.0)), 7);
    keep(ShaftMid(), 15);
    const auto free = [&](P2 p, double rad) { for (double x = -rad; x <= rad; ++x) for (double z = -rad; z <= rad; ++z) if (busy[WalkMap::Cell(In(p + P2{x, z}))]) return false; return true; };
    const auto put = [&](Kind kind, P2 p, double turn, double lean, double size) {
      Thing t;
      t.kind = kind;
      t.at = In(p);
      t.turn = turn;
      t.lean = lean;
      t.size = size;
      t.y = L.High(t.at.x, t.at.z);
      t.look = static_cast<uint32_t>(r.Int(1 << 20));
      L.things.push_back(t);
      return static_cast<int>(L.things.size()) - 1;
    };
    // two rows of poles, as if there had been a road; they stand through flats and channels alike
    for (int row = 0; row < 2; ++row) {
      P2 p{Level::WallX(0) + (row ? -34 : 34), r.Range(0, kSize)};
      double turn = row ? kPi + r.Range(-.5, .5) : r.Range(-.5, .5);
      for (int k = 0; k < 10; ++k) {
        if (free(p, 1)) { const int at = put(Pole, p, turn, r.Range(-.13, .13), 1); L.things[static_cast<size_t>(at)].look = static_cast<uint32_t>(row * 100 + k); keep(p, 2); }
        turn += r.Range(-.10, .10);
        p = p + Dir(turn) * 24;
      }
    }
    struct Lot { Kind kind; int count; double room, size0, size1, lean; };
    static const Lot kLots[] = {{Roof, 13, 6, .85, 1.15, .12}, {Stakes, 26, 6, .8, 1.2, 0}, {LampPost, 12, 1, 1, 1, .10}, {SunkCar, 12, 3, 1, 1, .20}, {Buoy, 13, 2, .8, 1.3, .5}, {Anchor, 9, 2, .9, 1.3, 0}, {Crates, 22, 2, .8, 1.2, .1}, {Pots, 26, 2, .8, 1.1, .1}, {Tyre, 22, 1, .9, 1.2, .1}, {Driftwood, 34, 2, .7, 1.5, 0}, {Rock, 60, 2, .5, 1.6, 0}, {Bench, 5, 1, 1, 1, .1}, {Chair, 8, 1, 1, 1, .15}};
    for (const Lot& o : kLots) {
      int done = 0;
      for (int k = 0; k < 900 && done < o.count; ++k) {
        const double x = r.Range(0, kSize), z = r.Range(0, kSize);
        const P2 p{x, z};
        const double wall = FromWall(p);
        if (wall < (o.kind == Rock ? 5 : 9) || !free(p, o.room)) continue;
        const bool low = L.High(x, z) < -2.3;
        const bool may = o.kind == Rock || o.kind == Tyre || o.kind == Pots || o.kind == SunkCar || o.kind == Driftwood;
        if (!Firm(p, o.room) && !(may && low && L.High(x + 2, z) < -2.3 && L.High(x - 2, z) < -2.3 && L.High(x, z + 2) < -2.3 && L.High(x, z - 2) < -2.3)) continue;
        const double turn = r.Range(-kPi, kPi), lean = r.Range(-o.lean, o.lean), size = r.Range(o.size0, o.size1);
        put(o.kind, p, turn, lean, size);
        keep(p, o.room);
        ++done;
      }
    }
  }
  P2 ShaftMid() const { return L.out.at + Dir(L.out.turn) * 6; }

  bool Make() {
    Flats();
    // the way out: as far from the breakwater as one can be
    const int row = r.Int(kAcross), column = r.Chance(.5) ? 5 : 6;
    L.outFlat = Number(column, row);
    L.flats[static_cast<size_t>(L.outFlat)].at = {(column + .5) * kCell, (row + .5) * kCell};
    L.out.at = In(Unbent(L.flats[static_cast<size_t>(L.outFlat)].at));
    calm = L.out.at;
    Borders();
    Islands();
    Wall();
    Ramps();
    Heights();
    Crossings();
    Heights();
    Stranded();
    if (L.ships.size() + 1 < L.steps.size()) return false;
    if (!Trails()) return false;
    Adrift();
    if (!Mend()) return false;
    L.lay = std::make_shared<const Terrain>(lay);
    Things();
    return true;
  }
};

/** Boxes in the frame of something that stands at `at`. */
struct Boxes {
  std::vector<Upright>& out;
  P2 at;
  double turn, y;
  void Put(double x0, double z0, double x1, double z1, double y0, double y1) const {
    const P2 e = Dir(turn), s = plan::Left(e), m = at + e * ((x0 + x1) / 2) + s * ((z0 + z1) / 2);
    out.push_back({m.x, m.z, turn, (x1 - x0) / 2, (z1 - z0) / 2, y + y0, y + y1});
  }
};

} // namespace

// ---------------------------------------------------------------------------------------------------- the ground

double Level::High(double x, double z) const {
  const double u = x * kGrid / kSize, v = z * kGrid / kSize, fu = std::floor(u), fv = std::floor(v);
  const int i = Wrap(static_cast<int>(fu), kGrid), j = Wrap(static_cast<int>(fv), kGrid), i1 = i + 1 == kGrid ? 0 : i + 1, j1 = j + 1 == kGrid ? 0 : j + 1;
  const double a = u - fu, b = v - fv;
  const auto at = [&](int p, int q) { return static_cast<double>(high[static_cast<size_t>(q) * kGrid + static_cast<size_t>(p)]); };
  return (at(i, j) * (1 - a) + at(i1, j) * a) * (1 - b) + (at(i, j1) * (1 - a) + at(i1, j1) * a) * b;
}
double Level::Fine(double x, double z, Bank* in) const {
  if (!lay) return High(x, z);
  const P2 p = In({x, z});
  Bank bank;
  double h = LandOf(flats, *lay, p, &bank);
  for (const Crossing& c : crossings) {
    if (c.how != Over::Dam) continue;
    const double top = DamOf(c, lay->seed, p);
    if (top > h) { h = top; bank.who = -1; }
  }
  if (in) *in = bank;
  return h;
}
P2 Level::Rise(double x, double z) const {
  constexpr double d = .3;
  return {(High(x + d, z) - High(x - d, z)) / (2 * d), (High(x, z + d) - High(x, z - d)) / (2 * d)};
}
double Level::WallX(double z) { const double t = 2 * kPi * z / kSize; return 5.0 * std::sin(t + .6) + 2.2 * std::sin(3 * t + 2.0); }
double Level::WallTurn(double z) { return std::atan2(2.0, WallX(z + 1) - WallX(z - 1)); }
P2 Level::ShaftAt(double along, double across) const { const P2 e = Dir(out.turn); return out.at + e * along + plan::Left(e) * across; }
bool Level::InShaft(double x, double z, double more) const {
  const P2 d = To(out.at, {x, z}), e = Dir(out.turn);
  const double u = plan::Dot(d, e), v = plan::Cross(e, d);
  return u > .55 - more && u < .6 + kDownSteps * kDownRun + more && std::fabs(v) < kDownHalf + more;
}

bool Build(Level& out, uint32_t seed, const std::function<void(int, const std::function<void(int)>&)>& each) {
  for (uint32_t attempt = 0; attempt < 12; ++attempt) {
    out = Level();
    out.seed = seed;
    Maker m(out, Hash(seed, attempt, 901), each);
    if (m.Make()) return true;
  }
  return false;
}

uint64_t PrintOf(const Level& l) {
  uint64_t h = 1469598103934665603ull;
  const auto mix = [&](double v) { h = (h ^ static_cast<uint64_t>(static_cast<int64_t>(std::llround(v * 1000)))) * 1099511628211ull; };
  for (size_t k = 0; k < l.high.size(); k += 977) mix(static_cast<double>(l.high[k]));
  for (const Crossing& c : l.crossings) { mix(c.at.x); mix(c.at.z); mix(static_cast<double>(c.how)); }
  for (const Ship& s : l.ships) { mix(s.at.x); mix(s.at.z); mix(s.turn); }
  for (const Trail& t : l.trails) mix(static_cast<double>(t.prints.size()));
  for (const Thing& t : l.things) { mix(t.at.x); mix(t.at.z); mix(t.kind); }
  mix(l.out.at.x); mix(l.out.at.z); mix(l.startZ);
  return h;
}

// ---------------------------------------------------------------------------------------------------- what is solid

double Lies(double lie, double water, double draws) { return std::max(lie, water - draws); }

void BargeSolids(const Crossing& c, double under, std::vector<Upright>& out) {
  Boxes{out, c.at, c.turn, under}.Put(-c.hull / 2, -kBargeHalf, c.hull / 2, kBargeHalf, 0, kHullHigh);
}
void ShipSolids(const Ship& s, double lie, std::vector<Upright>& out) {
  const Boxes b{out, s.at, s.turn, lie};
  const double k = s.size, over = std::fabs(std::sin(s.roll)) * kShipHigh * .55 * k, l = kShipLong / 2 * k, w = kShipWide / 2 * k;
  const double lo = -w - (s.roll < 0 ? over : 0), hi = w + (s.roll > 0 ? over : 0);
  b.Put(-l, lo * .8, l * .35, hi * .8, -.5, 3.2 * k);
  b.Put(-l * .85, lo, l * .2, hi, -.5, 3.0 * k);
  b.Put(l * .35, lo * .62, l * .72, hi * .62, -.5, 3.2 * k);
  b.Put(l * .72, lo * .28, l * .97, hi * .28, -.5, 3.2 * k);
}

void Solids(const Level& l, std::vector<Upright>& out) {
  // the breakwater
  constexpr int n = 120;
  for (int k = 0; k < n; ++k) {
    const double z = (k + .5) * kSize / n, t = Level::WallTurn(z);
    out.push_back({Level::WallX(z), z, t, kSize / n / 2 + .12, kWallHalf, -1, kWallTop});
  }
  for (const Steps& s : l.steps) {
    const Boxes b{out, s.top, Level::WallTurn(s.top.z), 0};
    const double w = kStepsWide / 2 + .02;
    b.Put(-.5, -w, .5, w, -1, kWallTop);
    for (int k = 1; k < kWallSteps; ++k) {
      const double u = .5 + (k - 1) * kStepLong, top = kWallTop * (1 - static_cast<double>(k) / kWallSteps);
      if (s.way > 0) b.Put(u, -w, u + kStepLong, w, -1, top); else b.Put(-u - kStepLong, -w, -u, w, -1, top);
    }
  }
  {
    const double z = l.startZ, t = Level::WallTurn(z);
    const P2 e = Dir(t), east{e.z, -e.x};
    Boxes{out, P2{Level::WallX(z), z} + east * -1.05, t, kWallTop}.Put(-1.3, -1.15, 1.3, 1.15, 0, 2.7);
  }
  for (const Crossing& c : l.crossings) {
    const Boxes b{out, c.at, c.turn, 0};
    const double h = c.span / 2 + .7;
    if (c.how == Over::Bridge) {
      b.Put(-h, -kBridgeHalf, h, kBridgeHalf, kDeck - .10, kDeck);
      for (double u : {-c.span / 6, c.span / 6}) for (double v : {-kBridgeHalf + .08, kBridgeHalf - .08}) b.Put(u - .08, v - .08, u + .08, v + .08, -3.1, kDeck - .10);
    } else if (c.how == Over::Barge) {
      for (int s : {-1, 1}) {
        const double in = c.hull / 2 + .06;
        b.Put(s > 0 ? in : -h, -kStageHalf, s > 0 ? h : -in, kStageHalf, kDeck - .10, kDeck);
        for (double v : {-kStageHalf + .08, kStageHalf - .08}) b.Put(s * (in + .2) - .08, v - .08, s * (in + .2) + .08, v + .08, -3.1, kDeck - .10);
      }
    }
  }
  for (const Ship& s : l.ships) if (!s.floats) ShipSolids(s, s.lie, out);
  for (const Thing& t : l.things) {
    const Boxes b{out, t.at, t.turn, t.y};
    const double k = t.size;
    switch (t.kind) {
      case Roof: b.Put(-3.2 * k, -2.5 * k, 3.2 * k, 2.5 * k, -1, .5); b.Put(-3.0 * k, -1.3 * k, 3.0 * k, 1.3 * k, .5, 2.0 * k); break;
      case Pole: case LampPost: b.Put(-.14, -.14, .14, .14, -.5, 4); break;
      case Stakes: for (double v : {-1.8, 0.0, 1.8}) b.Put(-3.6 * k, v * k - .06, 3.6 * k, v * k + .06, -.5, 1.0); break;
      case Buoy: b.Put(-.7 * k, -.7 * k, .7 * k, .7 * k, -.5, 1.5 * k); break;
      case Anchor: b.Put(-.8 * k, -.3 * k, .8 * k, .3 * k, -.5, .5); break;
      case SunkCar: b.Put(-2.0, -.85, 2.0, .85, -.5, .85); b.Put(-1.2, -.75, .9, .75, .85, 1.1); break;
      case Crates: b.Put(-.6 * k, -.5 * k, .6 * k, .5 * k, -.5, .8 * k); break;
      case Pots: b.Put(-.6 * k, -.6 * k, .6 * k, .6 * k, -.5, .6 * k); break;
      case Driftwood: b.Put(-1.4 * k, -.18 * k, 1.4 * k, .18 * k, -.5, .3 * k); break;
      case Rock: b.Put(-.6 * k, -.5 * k, .6 * k, .5 * k, -.5, .55 * k); break;
      case Bench: b.Put(-.8, -.25, .8, .25, -.5, .45); break;
      case Chair: b.Put(-.24, -.24, .24, .24, -.5, .8); break;
      default: break;
    }
  }
  { // the way down
    const Boxes b{out, l.out.at, l.out.turn, l.out.y};
    const double w = kDownHalf, end = .6 + kDownSteps * kDownRun, deep = kSill - kDownSteps * kDownRise, hall = end + kDownHall;
    b.Put(-.9, -w - .3, -.3, w + .3, -1, kSill / 2);
    b.Put(-.3, -w - .3, .6, w + .3, -1, kSill);
    b.Put(end, -w - 1.5, end + 1.5, w + 1.5, deep + kDownHigh, .12);
    for (int k = 1; k <= kDownSteps; ++k) b.Put(.6 + (k - 1) * kDownRun, -w, k == kDownSteps ? hall : .6 + k * kDownRun, w, deep - .4, kSill - k * kDownRise);
    for (int s : {-1, 1}) { b.Put(-.9, s > 0 ? w : -w - 1.5, end + 1.5, s > 0 ? w + 1.5 : -w, deep, .12); b.Put(.0, s > 0 ? w : -w - .25, end + .25, s > 0 ? w + .25 : -w, deep, kSill + .85); b.Put(end, s > 0 ? w : -w - .3, hall, s > 0 ? w + .3 : -w, deep, deep + kDownHigh); }
    b.Put(end, -w - .25, end + .25, w + .25, deep + kDownHigh, kSill + .85);
    b.Put(end, -w, hall, w, deep + kDownHigh, deep + kDownHigh + .3);
    b.Put(hall, -w, hall + .3, w, deep, deep + kDownHigh);
  }
}

// ---------------------------------------------------------------------------------------------------- on foot

size_t WalkMap::Cell(P2 p) {
  const P2 q = In(p);
  return static_cast<size_t>(std::min(kSide - 1, static_cast<int>(q.z))) * kSide + static_cast<size_t>(std::min(kSide - 1, static_cast<int>(q.x)));
}
P2 WalkMap::Middle(size_t c) { c %= kCells; return {static_cast<double>(c % kSide) + .5, static_cast<double>(c / kSide) + .5}; }

WalkMap::WalkMap(const Level& l, bool flood) {
  high_.assign(kCells * 2, 0);
  open_.assign(kCells * 2, 0);
  for (size_t c = 0; c < kCells; ++c) {
    const P2 p = Middle(c);
    high_[c] = static_cast<float>(l.High(p.x, p.z));
    open_[c] = (!flood || static_cast<double>(high_[c]) > kFlood - kWade) && !l.InShaft(p.x, p.z, .4);
  }
  // what stands in the way
  std::vector<Upright> all;
  Solids(l, all);
  for (const Ship& s : l.ships) if (s.floats) ShipSolids(s, Lies(s.lie, flood ? kFlood : kEbb, .9), all);
  if (!flood) for (const Crossing& c : l.crossings) if (c.how == Over::Barge) BargeSolids(c, c.lie, all);
  for (const Upright& u : all) {
    const double far = std::hypot(u.hx, u.hz) + .4;
    for (double x = std::floor(u.x - far); x <= u.x + far; ++x)
      for (double z = std::floor(u.z - far); z <= u.z + far; ++z) {
        const size_t c = Cell({x + .5, z + .5});
        const double h = static_cast<double>(high_[c]);
        if (u.y1 < h + foot::kStepUp || u.y0 > h + 1.6) continue;
        if (foot::Apart(u, x + .5, z + .5) < .3) open_[c] = 0;
      }
  }
  // planks: the squares under the middle line
  const auto plank = [&](P2 a, P2 b, double ya, double yb) {
    const double len = plan::Length(b - a);
    for (double t = 0; t <= len + 1e-9; t += .25) {
      const size_t c = Cell(a + (b - a) * (t / std::max(len, 1e-9))) + kCells;
      open_[c] = 1;
      high_[c] = static_cast<float>(Mix(ya, yb, t / std::max(len, 1e-9)));
    }
  };
  for (const Crossing& c : l.crossings) {
    if (c.how == Over::Dam || (c.how == Over::Barge && !flood)) continue;
    const P2 e = Dir(c.turn);
    plank(c.a - e * .7, c.b + e * .7, kDeck, kDeck);
  }
  for (double z = 0; z < kSize; z += .5) plank({Level::WallX(z), z}, {Level::WallX(z + .5), z + .5}, kWallTop, kWallTop);
  for (const Steps& s : l.steps) {
    const P2 e = Dir(Level::WallTurn(s.top.z)), east{e.z, -e.x};
    plank(s.top - east * (s.side * (kWallHalf + kStepsWide / 2)), s.top, kWallTop, kWallTop);
    const P2 foot = s.top + e * (s.way * (.5 + kWallSteps * kStepLong));
    plank(s.top, foot, kWallTop, .1);
    const size_t c = Cell(foot + e * (s.way * .5));
    open_[c] = 1;
  }
}

void WalkMap::Next(size_t c, int slide, const std::function<void(size_t, double)>& fn) const {
  const size_t base = c % kCells;
  const int i = static_cast<int>(base % kSide), j = static_cast<int>(base / kSide);
  const double h = static_cast<double>(high_[c]);
  for (int dj = -1; dj <= 1; ++dj)
    for (int di = -1; di <= 1; ++di) {
      const double far = di && dj ? 1.41421356 : di || dj ? 1 : .3;
      const size_t to = static_cast<size_t>(Wrap(j + dj, kSide)) * kSide + static_cast<size_t>(Wrap(i + di, kSide));
      for (size_t d : {to, to + kCells}) {
        if (d == c || !open_[d]) continue;
        const bool planks = d >= kCells || c >= kCells;
        const double up = static_cast<double>(high_[d]) - h;
        const double most = planks ? (d >= kCells && c >= kCells ? .75 * far : .36) : kSteep * .82 * far;
        if (std::fabs(up) <= most || (slide && up * slide < 0 && std::fabs(up) < 3.2)) fn(d, far);
      }
    }
}

std::vector<size_t> WalkMap::Way(size_t from, size_t to, const std::vector<float>* dear) const {
  std::vector<float> cost(kCells * 2, 1e9f);
  std::vector<uint32_t> before(kCells * 2, 0xffffffffu);
  using Item = std::pair<float, uint32_t>;
  std::priority_queue<Item, std::vector<Item>, std::greater<Item>> open;
  const P2 goal = Middle(to);
  if (!open_[from] || !open_[to]) return {};
  cost[from] = 0;
  open.push({0.f, static_cast<uint32_t>(from)});
  while (!open.empty()) {
    const Item top = open.top();
    open.pop();
    const size_t c = top.second;
    if (c == to) break;
    if (static_cast<double>(top.first) > static_cast<double>(cost[c]) + Apart(Middle(c), goal) + .01) continue;
    Next(c, 0, [&](size_t d, double l) {
      const double lift = std::fabs(static_cast<double>(high_[d]) - static_cast<double>(high_[c]));
      const float g = cost[c] + static_cast<float>(l * (1 + (dear ? static_cast<double>((*dear)[d]) : 0)) + lift * .6);
      if (g < cost[d] - 1e-4f) { cost[d] = g; before[d] = static_cast<uint32_t>(c); open.push({g + static_cast<float>(Apart(Middle(d), goal)), static_cast<uint32_t>(d)}); }
    });
  }
  if (cost[to] > 1e8f) return {};
  std::vector<size_t> way;
  for (size_t c = to; ; c = before[c]) { way.push_back(c); if (c == from) break; }
  std::reverse(way.begin(), way.end());
  return way;
}

std::vector<uint8_t> WalkMap::Reached(size_t from, bool slide, bool back) const {
  std::vector<uint8_t> in(kCells * 2, 0);
  if (!open_[from]) return in;
  // gently one can go either way; only sliding has a direction
  std::vector<uint32_t> all{static_cast<uint32_t>(from)};
  in[from] = 1;
  for (size_t k = 0; k < all.size(); ++k) Next(all[k], slide ? back ? -1 : 1 : 0, [&](size_t d, double) { if (!in[d]) { in[d] = 1; all.push_back(static_cast<uint32_t>(d)); } });
  return in;
}

} // namespace sea
} // namespace yr
