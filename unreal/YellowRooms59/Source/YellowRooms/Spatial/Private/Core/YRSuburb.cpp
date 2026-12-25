#include "Core/YRSuburb.h"

#include "Core/YRRng.h"
#include "YRPlanFit.h"

#include <algorithm>
#include <cmath>

namespace yr {
namespace suburb {

using kit::Kit;
using kit::kPi;
using kit::Lot;
using plan::P2;
using plan::Poly;

double HighOf(int kind) {
  if (kind <= Gap) return kSky;
  switch (kind) {
    case Doorway: return 2.1;
    case Passage: case Folded: return 2.5;
    case Store: case Bath: return 2.45;
    default: return 2.65;
  }
}

P2 At(const House& h, double u, double v) {
  const P2 e{std::cos(h.turn), std::sin(h.turn)};
  return h.at + e * u + plan::Left(e) * v;
}
P2 Normal(const House& h, Face side) {
  const P2 e{std::cos(h.turn), std::sin(h.turn)};
  return side == Front ? plan::Left(e) * -1 : side == Back ? plan::Left(e) : side == West ? e * -1 : e;
}
double EavesOf(const House& h) { return h.storeys == 1 ? 2.95 : 5.6; }

namespace {

constexpr double kEdge = 6;         // the hedge all round the estate
constexpr double kPavement = 1.7;
constexpr double kDoor = 1.16;     // so wide that a body gets through at any angle
constexpr double kOutWall = .25;    // through the outer wall of a house into a room
constexpr double kTile = 10;

/** A line that parts two convex outlines, `a` on its left. */
struct Part { P2 at, dir; double gap = -1; };
/** The line with the most room between them; it runs `from` m off the face of `a` (counted back from `b` when negative). */
Part Between(const Poly& a, const Poly& b) {
  Part best;
  for (int w = 0; w < 2; ++w) {
    const Poly& p = w ? b : a;
    const Poly& o = w ? a : b;
    for (size_t k = 0; k < p.size(); ++k) {
      const P2 s = p[k], e = plan::Unit(p[(k + 1) % p.size()] - s);
      double least = 1e18;
      for (P2 q : o) least = std::min(least, -plan::Cross(e, q - s));
      if (least > best.gap) { best.gap = least; best.dir = w ? e * -1 : e; best.at = w ? s - plan::Left(e) * least : s; }
    }
  }
  return best;
}

/** How far it is to walk, on half metre squares: coarser than the plan, and enough to point the way. */
struct Far {
  int nx = 0, nz = 0;
  std::vector<float> d;
  std::vector<uint8_t> can;
  static constexpr double kStep = .5;
  void Begin(const Kit& K, const std::vector<uint8_t>& passable) {
    nx = K.nx / 2;
    nz = K.nz / 2;
    can.assign(static_cast<size_t>(nx) * nz, 0);
    for (int j = 1; j < nz - 1; ++j)
      for (int i = 1; i < nx - 1; ++i) {
        const size_t c = static_cast<size_t>(j * 2) * K.nx + i * 2;
        can[static_cast<size_t>(j) * nx + i] = passable[c] || passable[c + 1] || passable[c + static_cast<size_t>(K.nx)] || passable[c + static_cast<size_t>(K.nx) + 1];
      }
  }
  int Of(P2 q) const {
    const int i = static_cast<int>(q.x / kStep), j = static_cast<int>(q.z / kStep);
    int best = -1, least = 99;
    for (int b = -2; b <= 2; ++b) for (int a = -2; a <= 2; ++a) {
      const int x = i + a, z = j + b;
      if (x > 0 && z > 0 && x < nx - 1 && z < nz - 1 && can[static_cast<size_t>(z) * nx + x] && a * a + b * b < least) { least = a * a + b * b; best = z * nx + x; }
    }
    return best;
  }
  P2 Mid(int c) const { return {(c % nx + .5) * kStep, (static_cast<double>(c / nx) + .5) * kStep}; }
  void Fill(const std::vector<P2>& from) {
    d.assign(can.size(), 1e9f);
    std::vector<std::vector<int>> ring(16);
    std::vector<int> best(can.size(), 1 << 30);
    int left = 0;
    for (P2 q : from) { const int c = Of(q); if (c >= 0) { best[static_cast<size_t>(c)] = 0; ring[0].push_back(c); ++left; } }
    for (int t = 0; left > 0; ++t) {
      std::vector<int> now;
      now.swap(ring[static_cast<size_t>(t & 15)]);
      for (int c : now) {
        --left;
        if (best[static_cast<size_t>(c)] != t) continue;
        d[static_cast<size_t>(c)] = static_cast<float>(t * kStep / 10);
        for (int b = -1; b <= 1; ++b) for (int a = -1; a <= 1; ++a) {
          const int o = c + b * nx + a, cost = t + (a && b ? 14 : 10);
          if ((!a && !b) || !can[static_cast<size_t>(o)] || (a && b && !(can[static_cast<size_t>(c + a)] && can[static_cast<size_t>(c + b * nx)])) || cost >= best[static_cast<size_t>(o)]) continue;
          best[static_cast<size_t>(o)] = cost;
          ring[static_cast<size_t>(cost & 15)].push_back(o);
          ++left;
        }
      }
    }
  }
  double From(P2 q) const { const int c = Of(q); return c < 0 ? 1e9 : static_cast<double>(d[static_cast<size_t>(c)]); }
  /** The way to go from a point: towards where one is after `ahead` metres. */
  bool Way(P2 q, double ahead, P2* dir) const {
    int c = Of(q);
    if (c < 0 || d[static_cast<size_t>(c)] > 1e8f) return false;
    const float stop = d[static_cast<size_t>(c)] - static_cast<float>(ahead);
    for (int t = 0; t < 400 && d[static_cast<size_t>(c)] > std::max(stop, 0.f); ++t) {
      int n = c;
      for (int b = -1; b <= 1; ++b) for (int a = -1; a <= 1; ++a) { const int o = c + b * nx + a; if (can[static_cast<size_t>(o)] && d[static_cast<size_t>(o)] < d[static_cast<size_t>(n)]) n = o; }
      if (n == c) break;
      c = n;
    }
    const P2 v = Mid(c) - q;
    if (plan::Length(v) < .6) return false;
    *dir = plan::Unit(v);
    return true;
  }
};

struct Builder {
  Level& L;
  Rng r;
  Kit K;
  kit::Fitter F;
  Builder(Level& level, uint32_t seed) : L(level), r(seed), K(level.map, r), F(K, level.seed) {
    K.stays = [](int kind) { return Outdoors(kind); };
    F.together = [](int kind) { return Outdoors(kind); };
  }

  uint32_t H(int a, int b) const { return Hash(L.seed, static_cast<uint32_t>(a), static_cast<uint32_t>(b)); }
  double H01(int a, int b) const { return H(a, b) / 4294967296.0; }
  int KindAt(P2 q) const { const int s = L.map.FloorAt(q); return s < 0 ? -1 : L.map.shapes[static_cast<size_t>(s)].kind; }
  int AddZone(double turn) {
    L.zones.push_back({turn, r.Int(6)});
    return static_cast<int>(L.zones.size()) - 1;
  }
  bool Within(P2 q, double by) const { return q.x > by && q.z > by && q.x < kSide - by && q.z < kSide - by; }

  // ---------------------------------------------------------------- what takes up ground, by 20 m bins
  static constexpr double kBin = 20;
  static constexpr int kBins = static_cast<int>(kSide / kBin) + 1;
  struct Bins {
    std::vector<Poly> all;
    std::vector<std::vector<int>> cell = std::vector<std::vector<int>>(static_cast<size_t>(kBins) * kBins);
    template <class Fn> static void Of(const Poly& p, double grow, Fn fn) {
      double x0 = 1e9, x1 = -1e9, z0 = 1e9, z1 = -1e9;
      for (P2 q : p) { x0 = std::min(x0, q.x); x1 = std::max(x1, q.x); z0 = std::min(z0, q.z); z1 = std::max(z1, q.z); }
      const auto C = [](double t) { return std::min(kBins - 1, std::max(0, static_cast<int>(t / kBin))); };
      for (int j = C(z0 - grow); j <= C(z1 + grow); ++j) for (int i = C(x0 - grow); i <= C(x1 + grow); ++i) fn(static_cast<size_t>(j) * kBins + static_cast<size_t>(i));
    }
    int Add(const Poly& p) { const int id = static_cast<int>(all.size()); all.push_back(p); Of(p, 0, [&](size_t c) { cell[c].push_back(id); }); return id; }
    bool Hit(const Poly& p, double margin = 0) const { bool hit = false; Of(p, std::max(0.0, -margin), [&](size_t c) { for (int k : cell[c]) hit = hit || plan::Meet(p, all[static_cast<size_t>(k)], margin); }); return hit; }
    std::vector<int> Near(const Poly& p, double grow) const {
      std::vector<int> out;
      Of(p, grow, [&](size_t c) { out.insert(out.end(), cell[c].begin(), cell[c].end()); });
      std::sort(out.begin(), out.end());
      out.erase(std::unique(out.begin(), out.end()), out.end());
      return out;
    }
  };
  Bins roads, blocks; // blocks: by house (a grown one as a whole), then what is kept free
  std::vector<int> houseOf; // by block: the house, -1 for a grown one, -2 for free ground

  // ---------------------------------------------------------------- streets
  struct Box_ { double x0, z0, x1, z1; };
  std::vector<Box_> between;
  static P2 Warp(double x, double z) { return {x + 9 * std::sin(z / 21 + 1) + 8 * std::sin(x / 43 + z / 27), z + 9 * std::sin(x / 23 + 2) + 8 * std::sin(z / 41 - x / 29)}; }
  void AddStreet(P2 a, P2 b, double w) {
    Street s;
    s.w = w;
    s.name = static_cast<int>(H(static_cast<int>(L.streets.size()), 11) % static_cast<uint32_t>(kNames));
    const int n = std::max(1, static_cast<int>(plan::Length(b - a) / 6));
    for (int k = 0; k <= n; ++k) { const P2 q = a + (b - a) * (static_cast<double>(k) / n); s.line.push_back(Warp(q.x, q.z)); }
    L.streets.push_back(s);
  }
  void Cut(const Box_& b, int depth) {
    constexpr double kWide[7] = {8, 7, 6.4, 6, 5.4, 5, 5}, kMost = 78, kLeast = 34;
    const double w = b.x1 - b.x0, d = b.z1 - b.z0, road = kWide[std::min(depth, 6)];
    if (std::max(w, d) < kMost || (std::max(w, d) < kMost * 1.6 && r.Chance(.28)) || std::max(w, d) < 2 * kLeast + road) { between.push_back(b); return; }
    const double t = r.Range(.36, .64);
    if (w > d) {
      const double c = b.x0 + w * t;
      AddStreet({c, b.z0 - 5}, {c, b.z1 + 5}, road);
      Cut({b.x0, b.z0, c - road / 2, b.z1}, depth + 1);
      Cut({c + road / 2, b.z0, b.x1, b.z1}, depth + 1);
    } else {
      const double c = b.z0 + d * t;
      AddStreet({b.x0 - 5, c}, {b.x1 + 5, c}, road);
      Cut({b.x0, b.z0, b.x1, c - road / 2}, depth + 1);
      Cut({b.x0, c + road / 2, b.x1, b.z1}, depth + 1);
    }
  }
  void Streets() {
    Cut({-12, -12, kSide + 12, kSide + 12}, 0);
    for (const Box_& b : between) { // a dead end or two into every block
      const int n = 1 + r.Int(3) / 2;
      for (int k = 0; k < n; ++k) {
        const int from = r.Int(4);
        const double u = r.Range(.3, .7), l = r.Range(.38, .58), w = b.x1 - b.x0, d = b.z1 - b.z0;
        P2 p, q;
        if (from < 2) { const double x = b.x0 + w * u; p = {x, from ? b.z1 + 4 : b.z0 - 4}; q = {x, from ? b.z1 - d * l : b.z0 + d * l}; }
        else { const double z = b.z0 + d * u; p = {from == 3 ? b.x1 + 4 : b.x0 - 4, z}; q = {from == 3 ? b.x1 - w * l : b.x0 + w * l, z}; }
        AddStreet(p, q, 5.4);
        ends.push_back(L.streets.back().line.back());
      }
    }
  }
  std::vector<P2> ends; // of dead ends: a round place to turn
  void LayStreets() {
    for (int pass = 0; pass < 2; ++pass) {
      const int kind = pass ? Road : Pave;
      const double more = pass ? 0 : 2 * kPavement;
      for (const Street& s : L.streets)
        for (size_t k = 0; k + 1 < s.line.size(); ++k) {
          const P2 a = s.line[k], b = s.line[k + 1];
          if (!Within(a, kEdge) || !Within(b, kEdge)) continue;
          const Poly p = plan::Strip(a, b, s.w + more, .5);
          K.Lay(p, kind, 0, kSky);
          if (!pass) roads.Add(p);
        }
      for (P2 e : ends) if (Within(e, kEdge + 10)) { const Poly p = plan::Regular(e, 6.6 + more / 2, 14, 0); K.Lay(p, kind, 0, kSky); if (!pass) roads.Add(p); }
    }
  }

  // ---------------------------------------------------------------- houses
  static Poly Foot(const House& h, double grow = 0) { return Lot::Round(h.at, h.w + 2 * grow, h.d + 2 * grow, h.turn).Shape(); }
  void Shape(House& h) { // what follows from its look
    const uint32_t k = h.look;
    const bool flip = k & 1;
    const double hall = 2.3, rest = h.w - .2 - hall;
    const double left = h.w >= 11.5 ? rest * .56 : rest;
    h.doorU = (-h.w / 2 + .1 + left + hall / 2) * (flip ? -1 : 1);
    const double kitchen = (h.w - .2) * .56;
    h.backU = (-h.w / 2 + .1 + kitchen * .5) * (flip ? -1 : 1);
    h.storeys = ((k >> 1) & 7) < 3 ? 2 : 1;
    h.porch = ((k >> 4) & 7) < 5;
    h.chimney = ((k >> 7) & 3) > 0;
    h.garage = h.w > 11.5 && ((k >> 9) & 3) > 0;
    h.garageU = (-h.w / 2 + 2.0) * (flip ? -1 : 1);
  }
  int AddHouse(House h) {
    h.chunk = 0;
    L.houses.push_back(h);
    blocks.Add(Foot(h));
    houseOf.push_back(static_cast<int>(L.houses.size()) - 1);
    return static_cast<int>(L.houses.size()) - 1;
  }
  bool Free(const House& h, double gap) const {
    for (P2 q : Foot(h, gap)) if (!Within(q, kEdge + 4)) return false;
    return !blocks.Hit(Foot(h, gap)) && !roads.Hit(Foot(h, .9));
  }
  /** Facing a street: `n` from the house to the road. */
  static double Facing(P2 n) { const P2 u = plan::Left(n); return std::atan2(u.z, u.x); }

  struct Grown { Lot lot; int zone; };
  std::vector<Grown> giants;
  void Giants() {
    for (int t = 0; t < 4000 && giants.size() < 26; ++t) {
      const double w = r.Range(32, 76), d = r.Range(21, 42), turn = r.Range(0, 2 * kPi), e = std::hypot(w, d) / 2 + kEdge + 6;
      const double x = r.Range(e, kSide - e), z = r.Range(e, kSide - e);
      const Lot l = Lot::Round({x, z}, w, d, turn);
      if (blocks.Hit(Lot::Round({x, z}, w + 30, d + 30, turn).Shape())) continue;
      const int zone = AddZone(turn), id = static_cast<int>(giants.size());
      giants.push_back({l, zone});
      blocks.Add(l.Inset(-1.2).Shape());
      houseOf.push_back(-1);
      const int cols = std::max(2, static_cast<int>(std::lround(w / 12.5))), rows = std::max(1, static_cast<int>(std::lround(d / 11)));
      const uint32_t kin = H(id, 21);
      for (int j = 0; j < rows; ++j)
        for (int i = 0; i < cols; ++i) {
          House h;
          h.w = w / cols;
          h.d = d / rows;
          h.at = l.At(l.u0 + (i + .5) * h.w, l.v0 + (j + .5) * h.d);
          const bool round = j > 0 && j == rows - 1;
          h.turn = turn + (round ? kPi : 0);
          h.look = (kin & 0xffff0000u) | (H(id * 64 + j * 8 + i, 22) & 0xffffu); // of one family
          h.grown = id;
          h.seat = (i + 2 * j) & 3;
          h.number = 0;
          h.open = true;
          Shape(h);
          h.garage = false;
          h.joined[round ? East : West] = i > 0;
          h.joined[round ? West : East] = i + 1 < cols;
          h.joined[round ? Back : Front] = j > 0;
          h.joined[round ? Front : Back] = j + 1 < rows;
          L.houses.push_back(h);
        }
    }
    L.grown = static_cast<int>(giants.size());
  }
  void Playgrounds() {
    for (int t = 0; t < 3000 && L.swings.size() < 4; ++t) {
      const double x = r.Range(40, kSide - 40), z = r.Range(40, kSide - 40), turn = r.Range(0, kPi);
      const Poly p = plan::Oblong({x, z}, 19, 15, turn);
      if (blocks.Hit(p, -3) || roads.Hit(p, -.5)) continue;
      bool far = true;
      for (P2 q : L.swings) far = far && plan::Length(q - P2{x, z}) > 190;
      if (!far) continue;
      L.swings.push_back({x, z});
      grounds.push_back(turn);
      blocks.Add(p);
      houseOf.push_back(-2);
    }
  }
  std::vector<double> grounds; // by playground: how it lies

  /** Two houses side by side on the same street; false where there is no room. */
  bool Pair(const Street& s, size_t k, int side, uint32_t look, int number, int differs) {
    if (k + 1 >= s.line.size()) return false;
    const P2 a = s.line[k], b = s.line[k + 1], e = plan::Unit(b - a), n = plan::Left(e) * side; // n: from the house to the road
    House h;
    h.w = 12;
    h.d = 9.4;
    h.look = look;
    h.turn = Facing(n);
    h.number = number;
    Shape(h);
    h.garage = false;
    const P2 u{std::cos(h.turn), std::sin(h.turn)};
    const P2 mid = a - n * (s.w / 2 + kPavement + 4.2 + h.d / 2);
    House g = h;
    h.at = mid - u * 8.4;
    g.at = mid + u * 8.4;
    if (!Free(h, 2.6) || !Free(g, 2.6)) return false;
    if (differs) { (r.Chance(.5) ? h : g).differs = differs; g.number = number + 2; }
    const int i = AddHouse(h), j = AddHouse(g);
    L.houses[static_cast<size_t>(i)].twin = j;
    L.houses[static_cast<size_t>(j)].twin = i;
    return true;
  }
  bool Pairs() {
    std::vector<std::pair<int, int>> all;
    for (size_t s = 0; s < L.streets.size(); ++s) for (size_t k = 2; k + 3 < L.streets[s].line.size(); ++k) all.push_back({static_cast<int>(s), static_cast<int>(k)});
    for (size_t k = all.size(); k > 1; --k) std::swap(all[k - 1], all[static_cast<size_t>(r.Int(static_cast<int>(k)))]);
    // the one that counts, well inside the estate and on a stretch that hardly bends
    for (const auto& c : all) {
      const Street& s = L.streets[static_cast<size_t>(c.first)];
      const size_t k = static_cast<size_t>(c.second);
      const P2 q = s.line[k];
      if (!Within(q, 150) || plan::Dot(plan::Unit(s.line[k + 1] - s.line[k]), plan::Unit(s.line[k - 1] - s.line[k - 2])) < .97) continue;
      const int side = r.Chance(.5) ? 1 : -1, number = 11 + r.Int(80);
      // one storey, a porch, a chimney
      if (!Pair(s, k, side, (H(3, 31) & ~0x1feu) | (5u << 1) | (1u << 7), number, 0)) continue;
      const int first = static_cast<int>(L.houses.size()) - 2;
      const bool swap = r.Chance(.5);
      L.out = first + swap;
      L.in = first + !swap;
      break;
    }
    if (L.out < 0) return false;
    pairAt = (L.houses[static_cast<size_t>(L.out)].at + L.houses[static_cast<size_t>(L.in)].at) * .5;
    // and those that are only alike
    int made = 0;
    std::vector<P2> had{pairAt};
    for (const auto& c : all) {
      if (made >= 14) break;
      const Street& s = L.streets[static_cast<size_t>(c.first)];
      const P2 q = s.line[static_cast<size_t>(c.second)];
      if (!Within(q, 40)) continue;
      bool far = true;
      for (P2 o : had) far = far && plan::Length(o - q) > 75;
      if (!far) continue;
      const int side = r.Chance(.5) ? 1 : -1;
      if (!Pair(s, static_cast<size_t>(c.second), side, (H(made, 32) & ~0x1feu) | (5u << 1) | (1u << 7), 100 + 6 * made, 1 + made % kDiffers)) continue;
      had.push_back(q);
      ++made;
    }
    return made > 5;
  }
  P2 pairAt;

  void Rows() { // along both sides of every street
    constexpr double kSize[6][2] = {{10, 9}, {12, 9}, {13, 10}, {9.4, 9}, {15, 9.6}, {12, 9.4}};
    int count = 0;
    for (const Street& s : L.streets)
      for (int side = -1; side <= 1; side += 2) {
        int number = 1 + (side > 0) + 2 * r.Int(12);
        size_t k = 0;
        double t = 0, gap = 0;
        const double back = r.Range(2.2, 4.8);
        while (k + 1 < s.line.size()) {
          const P2 a = s.line[k], b = s.line[k + 1], e = plan::Unit(b - a), n = plan::Left(e) * side;
          const double l = plan::Length(b - a);
          if (t >= l) { t -= l; ++k; continue; }
          House h;
          const double* z = kSize[r.Int(6)];
          h.w = z[0];
          h.d = z[1];
          const double jitter = r.Range(-.4, .7);
          h.turn = Facing(n);
          h.at = a + e * t - n * (s.w / 2 + kPavement + back + jitter + h.d / 2);
          h.look = H(count, 23);
          ++count;
          gap = r.Range(1.9, 3.4);
          if (!Free(h, gap / 2)) { t += 1.6; continue; }
          Shape(h);
          h.open = r.Chance(.42);
          h.number = number;
          number += 2;
          AddHouse(h);
          t += h.w + gap;
        }
      }
  }
  void Behind() { // and at any angle on what is left between them
    constexpr double kSize[4][2] = {{10, 9}, {9.4, 9}, {12, 9}, {8.6, 8.4}};
    for (int t = 0; t < 26000; ++t) {
      House h;
      const double* z = kSize[r.Int(4)];
      h.w = z[0];
      h.d = z[1];
      const double x = r.Range(14, kSide - 14), y = r.Range(14, kSide - 14);
      h.turn = r.Range(0, 2 * kPi);
      h.at = {x, y};
      h.look = H(t, 24);
      if (!Free(h, 1.35)) continue;
      Shape(h);
      h.garage = false;
      h.open = r.Chance(.42);
      h.number = 200 + r.Int(700);
      AddHouse(h);
    }
  }

  // ---------------------------------------------------------------- gardens
  struct Edge_ { P2 at, dir; int what; double x; }; // what: -1 free, -2 a road, else the house beyond; x: 1 when a way runs along it
  void Plots() {
    for (size_t i = 0; i < L.houses.size(); ++i) {
      House& h = L.houses[i];
      if (h.grown >= 0) continue;
      const Poly me = Foot(h);
      const double back = H01(static_cast<int>(i), 41) * 6 + 7;
      Lot l = Lot::Round(h.at, h.w, h.d, h.turn);
      l.u0 -= 6; l.u1 += 6; l.v0 -= 8; l.v1 += back;
      Poly p = l.Shape();
      std::vector<Edge_> lines;
      for (size_t k = 0; k < p.size(); ++k) lines.push_back({p[k], plan::Unit(p[(k + 1) % p.size()] - p[k]), -1, 0});
      const auto Trim = [&](const Poly& other, int what) {
        const Part c = Between(me, other);
        if (c.gap < 0) return;
        double off = c.gap / 2, lane = 0;
        if (what == -2) off = c.gap - .04;
        else if (what >= 0) {
          const int a = std::min(what, static_cast<int>(i)), b = std::max(what, static_cast<int>(i));
          if (c.gap > 3.2 && H01(a * 31 + b, 42) < .55) { off = c.gap / 2 - .72; lane = 1; } // a way between the two
        } else off = c.gap - .8;
        const P2 at = c.at - plan::Left(c.dir) * off; // a lies to the left
        const Poly q = plan::LeftOf(p, at, c.dir);
        if (q.size() < 3 || plan::Area(q) < h.w * h.d) return;
        p = q;
        lines.push_back({at, c.dir, what, lane});
      };
      for (int k : roads.Near(p, 1)) if (plan::Meet(p, roads.all[static_cast<size_t>(k)])) Trim(roads.all[static_cast<size_t>(k)], -2);
      for (int k : blocks.Near(p, 9)) {
        const int o = houseOf[static_cast<size_t>(k)];
        if (o == static_cast<int>(i)) continue;
        Trim(blocks.all[static_cast<size_t>(k)], o >= 0 ? o : -3);
      }
      h.plot = p;
      Fences(static_cast<int>(i), lines);
    }
  }
  void Fences(int i, const std::vector<Edge_>& lines) {
    const House& h = L.houses[static_cast<size_t>(i)];
    const bool pair = i == L.out || i == L.in;
    for (size_t k = 0; k < h.plot.size(); ++k) {
      const P2 a = h.plot[k], b = h.plot[(k + 1) % h.plot.size()];
      const double l = plan::Length(b - a);
      if (l < .7) continue;
      const Edge_* e = nullptr;
      for (const Edge_& c : lines) if (std::abs(plan::Cross(c.dir, a - c.at)) < 1e-4 && std::abs(plan::Cross(c.dir, b - c.at)) < 1e-4) e = &c;
      if (!e) continue;
      if (e->what >= 0 && e->x < .5 && e->what < i) continue; // built by the other one
      const int other = e->what >= 0 && e->x < .5 ? e->what : -7;
      const double x = H01(i * 7 + other, 43 + static_cast<int>(e->x) + (other < 0 ? static_cast<int>(k) * 8 : 0));
      const uint32_t look = H(i, 44);
      Fence f;
      f.look = look;
      if (e->what == -2) { // towards the street mostly nothing
        if (pair || x < .52) continue;
        if (x < .70) f = {a, b, .06, .95, Line::Pickets, look};
        else if (x < .87) f = {a, b, .5, 1.05, Line::Hedge, look};
        else f = {a, b, .22, .8, Line::Bricks, look};
      } else {
        if (!pair && x < .05) continue;
        if (x < .50 || pair) f = {a, b, .10, 1.85, Line::Boards, look};
        else if (x < .78) f = {a, b, .6, 2.1, Line::Hedge, look};
        else if (x < .90) f = {a, b, .22, 1.8, Line::Bricks, look};
        else f = {a, b, .06, 1.6, Line::Wire, look};
      }
      const P2 in = plan::Left(plan::Unit(b - a)) * (e->what >= 0 && e->x < .5 ? 0 : f.thick / 2);
      f.a = a + in;
      f.b = b + in;
      raw.push_back(f);
    }
  }
  std::vector<Fence> raw;

  void Sheds() {
    for (size_t i = 0; i < L.houses.size(); ++i) {
      const House& h = L.houses[i];
      if (h.grown >= 0 || static_cast<int>(i) == L.out || static_cast<int>(i) == L.in || !r.Chance(.55)) continue;
      constexpr double kSize[3][2] = {{2.4, 2.0}, {3.0, 2.4}, {2.0, 1.8}};
      const double* z = kSize[r.Int(3)];
      for (int t = 0; t < 12; ++t) {
        const double u = r.Range(-h.w / 2 - 3, h.w / 2 + 3), v = r.Range(h.d / 2 + 2, h.d / 2 + 9), turn = h.turn + r.Int(4) * kPi / 2;
        const P2 at = At(h, u, v);
        const Poly p = plan::Oblong(at, z[0], z[1], turn);
        bool in = true;
        for (P2 q : p) in = in && plan::Inside(h.plot, q, -.45);
        if (!in || plan::Meet(p, Foot(h, 1.7))) continue;
        L.sheds.push_back({at, turn, z[0], z[1], 2.25, H(static_cast<int>(i), 45)});
        break;
      }
    }
  }

  // ---------------------------------------------------------------- the ground
  void Ground() {
    for (double z = 0; z < kSide; z += kTile) for (double x = 0; x < kSide; x += kTile) {
      const double x0 = std::max(2.0, x), z0 = std::max(2.0, z), x1 = std::min(kSide - 2, x + kTile), z1 = std::min(kSide - 2, z + kTile);
      K.Lay({{x0, z0}, {x1, z0}, {x1, z1}, {x0, z1}}, Lawn, 0, kSky);
    }
  }
  void Rim() { // a tall hedge round it all
    const P2 c[4] = {{kEdge - 1.5, kEdge - 1.5}, {kSide - kEdge + 1.5, kEdge - 1.5}, {kSide - kEdge + 1.5, kSide - kEdge + 1.5}, {kEdge - 1.5, kSide - kEdge + 1.5}};
    for (int k = 0; k < 4; ++k) {
      const P2 a = c[k], b = c[(k + 1) % 4];
      for (int i = 0; i < 35; ++i) raw.push_back({a + (b - a) * (i / 35.0), a + (b - a) * ((i + 1) / 35.0), 2.4, 3.6, Line::Hedge, 7});
    }
  }
  void LayFences() {
    for (const Fence& f : raw) K.Fill(plan::Strip(f.a, f.b, f.thick, f.thick / 2), 0);
    for (const Shed& s : L.sheds) K.Fill(plan::Oblong(s.at, s.w, s.d, s.turn), 0);
  }
  /** A board is missing here and there, or there never was a gate: ways from garden to garden. */
  void Breaks() {
    for (const Fence& f : raw) {
      const double l = plan::Length(f.b - f.a);
      if (f.thick > 1 || l < 3.2 || !r.Chance(l > 9 ? .62 : .42)) continue;
      const P2 e = plan::Unit(f.b - f.a), n = plan::Left(e);
      const double w = r.Range(kDoor, 1.9), t = r.Range(w / 2 + .3, l - w / 2 - .3), off = f.thick / 2;
      kit::Gap g;
      g.a = f.a + e * t - n * off;
      g.b = f.a + e * t + n * off;
      g.n = n;
      g.w = w;
      bool free = true;
      for (double s : {-.5, 0.0, .5}) for (double d : {.05, .5, .9}) for (P2 q : {g.a - n * d + e * (w * s), g.b + n * d + e * (w * s)}) { const int o = K.Open(q); free = free && o >= 0 && Outdoors(L.map.shapes[static_cast<size_t>(o)].kind); }
      const Poly whole = plan::Strip(g.a, g.b, w + .5, .7);
      for (const Poly& o : K.kept) free = free && !plan::Meet(whole, o);
      if (!free) continue;
      K.kept.push_back(whole);
      g.shape = K.Lay(plan::Strip(g.a, g.b, w), Doorway, 0, kSky);
      K.gaps.push_back(g);
    }
  }
  /** From a wall of the house straight out to the street, at most this far. */
  double Reach(const House& h, double u, double most) const {
    for (double t = .3; t < most; t += .2) { const int s = K.Open(At(h, u, -h.d / 2 - t)); if (s >= 0 && (L.map.shapes[static_cast<size_t>(s)].kind == Pave || L.map.shapes[static_cast<size_t>(s)].kind == Road)) return t + .3; }
    return -1;
  }
  std::vector<double> path; // by house: how far its front path runs, below 0: not as far as a street
  void Paths() {
    path.assign(L.houses.size(), -1);
    for (size_t i = 0; i < L.houses.size(); ++i) {
      House& h = L.houses[i];
      if (h.grown >= 0) continue;
      const double far = path[i] = Reach(h, h.doorU, 8.5);
      const double l = far > 0 ? far : 1.8;
      K.Lay(plan::Strip(At(h, h.doorU, -h.d / 2 + .05), At(h, h.doorU, -h.d / 2 - l), 1.3), Path, 0, kSky);
      if (h.garage) {
        const double g = Reach(h, h.garageU, 8.5);
        if (g < 2.5) h.garage = false;
        else K.Lay(plan::Strip(At(h, h.garageU, -h.d / 2 + .05), At(h, h.garageU, -h.d / 2 - g), 2.9), Drive, 0, kSky);
      }
    }
  }

  // ---------------------------------------------------------------- inside
  int Room(const Lot& l, int kind, int zone) { return K.AddRoom(l, kind, zone, HighOf(kind)); }
  void Door(const House& h, Face side, double at, int zone) {
    const P2 n = Normal(h, side);
    const P2 a = side == Front ? At(h, at, -h.d / 2) : side == Back ? At(h, at, h.d / 2) : side == West ? At(h, -h.w / 2, at) : At(h, h.w / 2, at);
    kit::Gap g;
    g.a = a;
    g.b = a - n * kOutWall;
    g.n = n * -1;
    g.w = kDoor;
    g.shape = K.Lay(plan::Strip(g.a, g.b, g.w), Doorway, zone, HighOf(Doorway));
    g.shut = true;
    K.kept.push_back(plan::Strip(g.a, g.b, g.w + .3, .3));
    K.gaps.push_back(g);
  }
  std::vector<int> zoneOf; // by house
  void Rooms(House& h, int zone) {
    const bool flip = h.look & 1;
    const Lot o = Lot::Round(h.at, h.w - .2, h.d - .2, h.turn);
    const auto Part = [&](double u0, double v0, double u1, double v1) { return flip ? o.Part(-u1, v0, -u0, v1) : o.Part(u0, v0, u1, v1); };
    const double hall = 2.3, rest = o.W() - hall, left = h.w >= 11.5 ? rest * .56 : rest;
    const double deep = std::min(4.3, std::max(3.7, o.D() * .44)), v = o.v1 - deep;
    const auto Any = [&](int kind) { return static_cast<int>(h.look >> 20) % 9 == 0 && kind != Hall && kind != Kitchen && r.Chance(.5) ? static_cast<int>(Odd) : kind; };
    Room(Part(o.u0, o.v0, o.u0 + left, v), Any(Living), zone);
    Room(Part(o.u0 + left, o.v0, o.u0 + left + hall, v), Hall, zone);
    if (rest - left > 2) Room(Part(o.u0 + left + hall, o.v0, o.u1, v), Any(Bedroom), zone);
    const double kitchen = o.W() * .56, bath = 2.5;
    Room(Part(o.u0, v, o.u0 + kitchen, o.v1), Kitchen, zone);
    if (o.W() - kitchen - bath > 2.4) {
      Room(Part(o.u0 + kitchen, v, o.u0 + kitchen + bath, o.v1), Bath, zone);
      Room(Part(o.u0 + kitchen + bath, v, o.u1, o.v1), Any(Bedroom), zone);
    } else {
      Room(Part(o.u0 + kitchen, v, o.u1, o.v1), Any(h.w < 10 ? Bath : Bedroom), zone);
    }
  }
  std::vector<uint8_t> grownZone;
  void Insides() {
    zoneOf.assign(L.houses.size(), 0);
    for (const Grown& g : giants) K.Fill(g.lot.Shape(), g.zone);
    for (size_t i = 0; i < L.houses.size(); ++i) {
      House& h = L.houses[i];
      if (h.grown >= 0) { zoneOf[i] = giants[static_cast<size_t>(h.grown)].zone; continue; }
      if (static_cast<int>(i) == L.in) h.open = true;
      if (static_cast<int>(i) == L.out) h.open = false;
      const int zone = zoneOf[i] = h.open || static_cast<int>(i) == L.out ? AddZone(h.turn) : 0;
      K.Fill(Foot(h), zone);
      if (!h.open) continue;
      Rooms(h, zone);
      if (static_cast<int>(i) != L.in) Door(h, Front, h.doorU, zone);
      Door(h, Back, h.backU, zone);
    }
    for (const Grown& g : giants) {
      kit::Bands how;
      how.kind = Passage;
      how.height = HighOf(Passage);
      how.cor0 = 1.7;
      how.cor1 = 2.2;
      how.band0 = 4.4;
      how.band1 = 8.4;
      how.block0 = 6;
      how.block1 = 13;
      how.cross = .8;
      how.drop = .3;
      K.Divide(g.lot.Inset(.1), how, g.zone, [&](const Lot& q) {
        K.Split(q, 5.4, 2.4, .3, [&](const Lot& p) {
          const double x = r(), small = std::min(p.W(), p.D());
          const int kind = small < 2.7 ? (x < .5 ? Store : Bath) : x < .24 ? Living : x < .42 ? Bedroom : x < .58 ? Kitchen : x < .70 ? Hall : x < .80 ? Store : x < .87 ? Bath : Odd;
          Room(p, kind, g.zone);
        });
      });
    }
    grownZone.assign(L.zones.size(), 0);
    for (const Grown& g : giants) grownZone[static_cast<size_t>(g.zone)] = 1;
    K.Folds(18, Passage, Folded, HighOf(Passage), [&](const Poly& p) {
      for (const Grown& g : giants) { bool in = true; for (P2 q : p) in = in && plan::Inside(g.lot.Shape(), q, -.2); if (in) return true; }
      return false;
    });
  }

  kit::Rule RuleOf(const kit::Space& a, const kit::Space& b) const {
    const kit::Space& p = a.kind <= b.kind ? a : b;
    const kit::Space& q = a.kind <= b.kind ? b : a;
    if (Outdoors(q.kind)) return {1, .55, 1.0, 1.7};                                // a gap in a fence
    if (Outdoors(p.kind)) return grownZone[static_cast<size_t>(q.zone)] ? kit::Rule{.8, .30, .98, .98} : kit::Rule{-1, 0, 1, 1}; // the other houses have their doors
    if (p.zone != q.zone) return {-1, 0, 1, 1};
    const auto is = [&](int x, int y) { return p.kind == x && q.kind == y; };
    if (q.kind == Folded || p.kind == Folded) return {.2, 1, 1.0, 1.2};
    if (q.kind == Passage || p.kind == Passage) return {.7, .45, .98, .98};
    if (p.kind == Hall || q.kind == Hall) return {.5, .75, .98, 1.3};
    if (is(Living, Kitchen)) return {.6, .55, 1.0, 1.9};
    if (q.kind == Bath || q.kind == Store) return {1.1, .1, .98, .98};
    return {1.6, .25, .98, .98};
  }

  /** Gaps in fences are open to the sky; and a house nobody gets into has no rooms. */
  void Heights() {
    for (House& h : L.houses) if (h.open && h.grown < 0 && K.Open(At(h, h.doorU, -h.d / 2 + 1)) < 0 && K.Open(At(h, h.backU, h.d / 2 - 1)) < 0) h.open = false;
    for (const kit::Gap& g : K.gaps) {
      const int a = K.Open(g.a - g.n * .3), b = K.Open(g.b + g.n * .3);
      if (a < 0 || b < 0 || !Outdoors(L.map.shapes[static_cast<size_t>(a)].kind) || !Outdoors(L.map.shapes[static_cast<size_t>(b)].kind)) continue;
      plan::Shape& s = L.map.shapes[static_cast<size_t>(g.shape)];
      s.kind = Gap;
      s.height = kSky;
      s.zone = 0;
    }
  }
  /** The two front doors, laid when all else has been joined without them. */
  void TheDoors() {
    const House& o = L.houses[static_cast<size_t>(L.out)];
    const House& i = L.houses[static_cast<size_t>(L.in)];
    const P2 in = Normal(o, Front) * -1;
    const double turn = std::atan2(in.z, in.x);
    const P2 a = At(o, o.doorU, -o.d / 2), b = At(i, i.doorU, -i.d / 2);
    L.door = {a.x, a.z, turn, kDoor, HighOf(Doorway)};
    L.latch = {b.x, b.z, turn, kDoor, HighOf(Doorway)};
    K.Lay(plan::Strip(a, a + in * .36, kDoor), Doorway, zoneOf[static_cast<size_t>(L.out)], HighOf(Doorway));
    K.Lay(plan::Strip(a + in * .34, a + in * 6.4, 2.0), WayOut, zoneOf[static_cast<size_t>(L.out)], 2.65);
    K.Lay(plan::Strip(b, b + in * kOutWall, kDoor), Doorway, zoneOf[static_cast<size_t>(L.in)], HighOf(Doorway));
    L.map.Finish();
  }

  // ---------------------------------------------------------------- signs
  Far toPair, toSwings;
  /** An arrow is only put up where following it brings one nearer. */
  static bool Arrow(const Far& to, P2 at, P2* way) {
    for (double ahead : {10.0, 7.0, 14.0, 5.0}) if (to.Way(at, ahead, way) && std::min(to.From(at + *way * 6), to.From(at + *way * 9)) < to.From(at) - 4) return true;
    return false;
  }
  bool Signs() {
    const std::vector<uint8_t> passable = K.Passable();
    toPair.Begin(K, passable);
    toSwings.Begin(K, passable);
    const House& o = L.houses[static_cast<size_t>(L.out)];
    const P2 before = pairAt + Normal(o, Front) * (o.d / 2 + 3);
    toPair.Fill({before});
    toSwings.Fill(L.swings);
    std::vector<P2> had;
    for (size_t s = 0; s < L.streets.size(); ++s) {
      const Street& st = L.streets[s];
      double gone = r.Range(4, 16);
      int side = r.Chance(.5) ? 1 : -1;
      for (size_t k = 0; k + 1 < st.line.size(); ++k) {
        gone += plan::Length(st.line[k + 1] - st.line[k]);
        if (gone < 30) continue;
        const P2 e = plan::Unit(st.line[k + 1] - st.line[k]), at = st.line[k] + plan::Left(e) * (side * (st.w / 2 + kPavement - .3));
        side = -side;
        const int shape = L.map.FloorAt(at);
        if (shape < 0 || L.map.shapes[static_cast<size_t>(shape)].kind != Pave || L.map.Clear(at, 1) < .8) continue;
        bool far = true;
        for (P2 q : had) far = far && plan::Length(q - at) > 26;
        if (!far) continue;
        Post p;
        p.at = at;
        p.turn = std::atan2(e.z, e.x);
        p.shape = shape;
        const P2 road = st.line[k];
        P2 way;
        const double left = toPair.From(road);
        if (left > 26 && left < 1e8 && Arrow(toPair, road, &way) && r.Chance(.8)) p.boards.push_back({Shows::Twins, std::atan2(way.z, way.x), 0});
        if (r.Chance(.35) && toSwings.From(road) > 20 && Arrow(toSwings, road, &way)) p.boards.push_back({Shows::Swings, std::atan2(way.z, way.x), 0});
        if (p.boards.empty() || r.Chance(.6)) p.boards.push_back({Shows::Street, p.turn, st.name});
        L.posts.push_back(p);
        had.push_back(at);
        gone = 0;
      }
    }
    // the start: on a street some way off, a sign in view
    int best = -1;
    double least = 1e9;
    for (size_t k = 0; k < L.posts.size(); ++k) {
      const Post& p = L.posts[k];
      if (p.boards[0].what != Shows::Twins) continue;
      const double d = toPair.From(p.at), off = std::abs(d - 340) + r.Range(0, 60);
      if (d > 230 && d < 520 && off < least) {
        for (double e : {-1.0, 1.0}) {
          const P2 u{std::cos(p.turn), std::sin(p.turn)}, q = p.at + u * (7.5 * e) + plan::Left(u) * 1.2, t = p.at + u * (7.5 * e) - plan::Left(u) * 1.2;
          for (P2 at : {q, t}) if (KindAt(at) == Road && L.map.Clear(at, 1.2) > 1.1 && L.map.Sees(at, p.at)) {
            const P2 look = plan::Unit(p.at - at);
            L.start = {at.x, at.z, plan::YawOf(plan::Unit(look + plan::Left(look) * (plan::Dot(plan::Left(look), L.streets.empty() ? P2{} : at - p.at) > 0 ? .25 : -.25)))};
            best = static_cast<int>(k);
            least = off;
          }
        }
      }
    }
    if (best < 0) return false;
    L.walk = toPair.From({L.start.x, L.start.z});
    return true;
  }

  // ---------------------------------------------------------------- lamps
  static constexpr double kHead = 4.9;
  void Lamps() {
    { // nothing right before the eyes of someone who has just come
      const P2 at{L.start.x, L.start.z}, look = plan::Facing(L.start.yaw);
      F.Hold(plan::Oblong(at, 2.4, 2.4, 0));
      F.Hold(plan::Strip(at, at + look * 7, 1.3));
    }
    int count = 0;
    for (size_t s = 0; s < L.streets.size(); ++s) {
      const Street& st = L.streets[s];
      const bool warm = H01(static_cast<int>(s), 51) < .6;
      double gone = r.Range(8, 24);
      int side = r.Chance(.5) ? 1 : -1;
      for (size_t k = 0; k + 1 < st.line.size(); ++k) {
        gone += plan::Length(st.line[k + 1] - st.line[k]);
        if (gone < 25) continue;
        const P2 e = plan::Unit(st.line[k + 1] - st.line[k]), n = plan::Left(e) * -side; // towards the road
        const P2 at = st.line[k] + e * 1.7 - n * (st.w / 2 + .35);
        const int shape = L.map.FloorAt(at);
        if (shape < 0 || L.map.shapes[static_cast<size_t>(shape)].kind != Pave) continue;
        side = -side;
        gone = 0;
        const P2 u{n.z, -n.x}; // so that the arm reaches along +v
        if (!Put(Thing::Streetlamp, at, std::atan2(u.z, u.x), .22, .22, kHead + .1, shape)) continue;
        const bool near = plan::Length(at - pairAt) < 26 || plan::Length(at - P2{L.start.x, L.start.z}) < 30, burns = near || H01(count, 52) < .64;
        const bool fails = !near && H01(count, 53) < .14;
        ++count;
        const size_t prop = L.map.props.size() - 1;
        L.map.props[prop].look = (L.map.props[prop].look & ~3u) | (burns ? 1u : 0u) | (warm ? 2u : 0u);
        if (!burns) continue;
        if (plan::Lamp* p = F.AddLamp(at + n * 1.15, kHead, std::atan2(u.z, u.x), 1, 0)) {
          p->zone = 1;
          p->warm = warm;
          p->style = fails ? static_cast<int>(p->key % 4u) : -1;
        }
      }
    }
    for (size_t i = 0; i < L.houses.size(); ++i) { // a light by the door
      const House& h = L.houses[i];
      const bool pair = static_cast<int>(i) == L.out || static_cast<int>(i) == L.in;
      if (h.grown >= 0 || !(pair || H01(static_cast<int>(i), 54) < .20)) continue;
      if (plan::Lamp* p = F.AddLamp(At(h, h.doorU, -h.d / 2 - .75), 2.35, h.turn, .22, 0)) { p->zone = 2; p->warm = true; }
    }
    for (size_t k = 0; k < K.rooms.size(); ++k) {
      const kit::Room& o = K.rooms[k];
      const bool grown = grownZone[static_cast<size_t>(o.zone)];
      const bool home = o.zone == zoneOf[static_cast<size_t>(L.in)] || H01(o.zone, 55) < .55;
      const double x = H01(static_cast<int>(k), 56);
      P2 at;
      if (!(grown ? x < .5 : home && x < .62) || !F.MiddleOf(o, &at)) continue;
      if (plan::Lamp* p = F.AddLamp(at, HighOf(o.kind) - .16, o.lot.turn, .26 + .16 * H01(static_cast<int>(k), 57))) { p->zone = 3; p->warm = o.kind != Kitchen && o.kind != Bath; p->style = H01(static_cast<int>(k), 58) < .07 ? 0 : -1; }
    }
    for (const kit::Way& w : K.ways) {
      const int n = std::max(1, static_cast<int>(std::lround(plan::Length(w.b - w.a) / 6.5)));
      for (int k = 0; k < n; ++k) {
        const P2 q = w.a + (w.b - w.a) * ((k + .5) / n);
        if (KindAt(q) != Passage || r.Chance(.30) || F.LampNear(q, 4.4)) continue;
        if (plan::Lamp* p = F.AddLamp(q, HighOf(Passage) - .16, std::atan2(w.b.z - w.a.z, w.b.x - w.a.x), .26)) { p->zone = 3; p->warm = true; }
      }
    }
    const P2 in{std::cos(L.door.turn), std::sin(L.door.turn)};
    if (plan::Lamp* p = F.AddLamp(P2{L.door.x, L.door.z} + in * 5.4, 2.5, L.door.turn, .5, 0)) p->zone = 4;
  }

  // ---------------------------------------------------------------- things
  bool Put(Thing kind, P2 at, double turn, double w, double d, double h, int shape) { return shape >= 0 && F.Put(static_cast<int>(kind), at, turn, w, d, h, shape); }
  bool Out(Thing kind, P2 at, double turn, double w, double d, double h) {
    const int s = L.map.FloorAt(at);
    return s >= 0 && L.map.shapes[static_cast<size_t>(s)].kind == Lawn && Put(kind, at, turn, w, d, h, s);
  }
  bool Against(Thing kind, double w, double d, double h, int shape, bool corner = false) { return F.Against(static_cast<int>(kind), w, d, h, shape, nullptr, nullptr, corner); }
  P2 BoxAt(size_t house, double back, double off) const { const House& h = L.houses[house]; return At(h, h.doorU + off, -h.d / 2 - (path[house] > 0 ? path[house] : 2.2) + back + .3); }
  bool BoxFits(size_t house, double back, double off) const {
    const P2 at = BoxAt(house, back, off);
    const int shape = L.map.FloorAt(at);
    return shape >= 0 && Outdoors(L.map.shapes[static_cast<size_t>(shape)].kind) && F.Stands(plan::Oblong(at, .26, .46, L.houses[house].turn), shape);
  }
  void PutBox(size_t house, double back, double off) {
    const P2 at = BoxAt(house, back, off);
    const int shape = L.map.FloorAt(at);
    if (!Put(Thing::Letterbox, at, L.houses[house].turn, .26, .46, kBoxHigh + .16, shape)) return;
    L.boxOf[house] = static_cast<int>(L.boxes.size());
    L.boxes.push_back({at, L.houses[house].turn, static_cast<int>(house), shape});
    L.map.props.back().look = static_cast<uint32_t>(L.boxes.size()) - 1;
  }
  /** Poles along one side of a street, where there is room behind the pavement. `look`: the street, and which pole along it. */
  void Poles() {
    for (size_t s = 0; s < L.streets.size(); ++s) {
      const Street& t = L.streets[s];
      if (H01(static_cast<int>(s), 64) > .72) continue;
      const int side = H01(static_cast<int>(s), 65) < .5 ? 1 : -1;
      double gone = 0, next = 4 + 10 * H01(static_cast<int>(s), 66);
      uint32_t n = 0;
      for (size_t k = 0; k + 1 < t.line.size(); ++k) {
        const P2 e = plan::Unit(t.line[k + 1] - t.line[k]);
        const double l = plan::Length(t.line[k + 1] - t.line[k]);
        for (double at = 0; at < l; at += 1.1) {
          if (gone + at < next) continue;
          for (double off : {.22, .5, -.30}) {
            const P2 q = t.line[k] + e * at + plan::Left(e) * (side * (t.w / 2 + kPavement + off));
            const int o = L.map.FloorAt(q);
            if (o < 0 || (KindAt(q) != Lawn && KindAt(q) != Pave) || L.map.Clear(q, .5) < .30) continue;
            if (!Put(Thing::Pole, q, std::atan2(e.z, e.x), .28, .28, kPoleHigh, o)) continue;
            L.map.props.back().look = static_cast<uint32_t>(s) << 12 | n++;
            next = gone + at + 27 + 9 * H01(static_cast<int>(s * 97 + k), 67);
            break;
          }
        }
        gone += l;
      }
    }
  }
  /** The wires between those that are left. */
  void Wires() {
    L.wires.clear();
    const plan::Prop* last = nullptr;
    for (const plan::Prop& p : L.map.props) {
      if (p.kind != static_cast<int>(Thing::Pole)) continue;
      const P2 a = last ? P2{last->x, last->z} : P2{}, b{p.x, p.z};
      if (last && last->look >> 12 == p.look >> 12 && plan::Length(b - a) < 60) {
        const double l = plan::Length(b - a), sag = l * l * .00042;
        constexpr int n = 9;
        for (int w = 0; w < 4; ++w) {
          const double x = w < 3 ? -.72 + .72 * w : .06, y = w == 3 ? 5.9 : w == 1 ? kPoleHigh + .13 : kPoleHigh - .30, more = w == 3 ? 1.5 : 1;
          const auto End = [&](const plan::Prop& o) { const P2 v = plan::Left(P2{std::cos(o.turn), std::sin(o.turn)}); return P2{o.x, o.z} + v * x; };
          const P2 from = End(*last), to = End(p);
          for (int k = 0; k < n; ++k) {
            const auto At3 = [&](double u) { const P2 q = from + (to - from) * u; return V3{q.x, y - sag * more * 4 * u * (1 - u), q.z}; };
            L.wires.push_back({At3(static_cast<double>(k) / n), At3((k + 1.0) / n)});
          }
        }
      }
      last = &p;
    }
  }
  void Outside() {
    for (size_t k = 0; k < L.posts.size(); ++k) if (Put(Thing::Signpost, L.posts[k].at, L.posts[k].turn, .12, .12, 2.9, L.posts[k].shape)) L.map.props.back().look = static_cast<uint32_t>(k);
    // letter boxes, and the bins beside them
    L.boxOf.assign(L.houses.size(), -1);
    for (size_t i = 0; i < L.houses.size(); ++i) { // at the same place before both of a pair
      const int o = L.houses[i].twin;
      const double s = L.houses[i].look & 2 ? 1 : -1;
      if (o > static_cast<int>(i)) for (double back : {.55, .9, 1.3, .3}) for (double off : {1.0, -1.0}) if (L.boxOf[i] < 0 && BoxFits(i, back, s * off) && BoxFits(static_cast<size_t>(o), back, s * off)) { PutBox(i, back, s * off); PutBox(static_cast<size_t>(o), back, s * off); }
    }
    for (size_t i = 0; i < L.houses.size(); ++i) {
      const House& h = L.houses[i];
      if (h.grown >= 0) continue;
      const bool pair = static_cast<int>(i) == L.out || static_cast<int>(i) == L.in;
      const double s = h.look & 2 ? 1 : -1;
      if (L.boxOf[i] < 0) for (double back : {.55, .9, 1.3, .3}) for (double off : {1.0, -1.0}) if (L.boxOf[i] < 0 && BoxFits(i, back, s * off)) PutBox(i, back, s * off);
      if (h.porch) for (double u : {-1.35, 1.35}) { const P2 q = At(h, h.doorU + u, -h.d / 2 - 1.45); Put(Thing::Porchpost, q, h.turn, .12, .12, 2.5, L.map.FloorAt(q)); }
      if (h.porch && h.differs != 3) for (double u : {-1.35, 1.35}) { const P2 q = At(h, h.doorU + u, -h.d / 2 - .70); Put(Thing::Rail, q, h.turn + kPi / 2, 1.3, .08, .92, L.map.FloorAt(q)); }
      if (!pair && H01(static_cast<int>(i), 61) < .5) { const P2 q = At(h, h.doorU - s * 1.5, -h.d / 2 - .55); Put(Thing::Bin, q, h.turn, .56, .6, 1.05, L.map.FloorAt(q)); }
      if (h.garage && H01(static_cast<int>(i), 62) < .62) { const P2 q = At(h, h.garageU, -h.d / 2 - 3.1); Put(Thing::Car, q, h.turn + kPi / 2, 4.3, 1.8, 1.45, L.map.FloorAt(q)); }
      for (double u = -h.w / 2 + .7; u < h.w / 2 - .5; u += 1.15) if (std::abs(u - h.doorU) > 1.7 && (!h.garage || std::abs(u - h.garageU) > 2) && Hash(h.look, static_cast<uint32_t>(std::lround(u * 10) + 400), 63) % 100u < 46) Out(Thing::Bush, At(h, u, -h.d / 2 - .62), h.turn, .95, .75, .9);
    }
    Poles();
    // cars left at the kerb
    for (const Street& s : L.streets)
      for (size_t k = 1; k + 1 < s.line.size(); ++k) {
        if (!r.Chance(.24)) continue;
        const P2 e = plan::Unit(s.line[k + 1] - s.line[k]);
        const int side = r.Chance(.5) ? 1 : -1;
        const P2 at = s.line[k] + e * 2.2 + plan::Left(e) * (side * (s.w / 2 - 1.05));
        if (s.w > 5.2) Put(Thing::Car, at, std::atan2(e.z, e.x) + (side > 0 ? kPi : 0), 4.3, 1.8, 1.45, L.map.FloorAt(at));
      }
    // trees along the streets
    for (const Street& s : L.streets)
      for (int side = -1; side <= 1; side += 2) {
        double next = r.Range(2, 14), gone = 0;
        for (size_t k = 0; k + 1 < s.line.size(); ++k) {
          gone += plan::Length(s.line[k + 1] - s.line[k]);
          if (gone < next) continue;
          const P2 e = plan::Unit(s.line[k + 1] - s.line[k]);
          const double off = r.Range(.5, 1.5), high = r.Range(6.5, 10.5), turn = r.Range(0, 6);
          Out(Thing::Tree, s.line[k] + plan::Left(e) * (side * (s.w / 2 + kPavement + off)), turn, .38, .38, high);
          next = gone + r.Range(8, 17);
        }
      }
    // gardens
    for (size_t i = 0; i < L.houses.size(); ++i) {
      const House& h = L.houses[i];
      if (h.grown >= 0) continue;
      const bool pair = static_cast<int>(i) == L.out || static_cast<int>(i) == L.in;
      if (pair) { Out(Thing::Washing, At(h, -1, h.d / 2 + 4.2), h.turn, 3.2, .3, 1.9); continue; } // the same in both
      const auto Spot = [&](double u0, double u1, double v0, double v1) { const double u = r.Range(u0, u1), v = r.Range(v0, v1); return At(h, u, v); };
      const int trees = r.Int(3);
      for (int k = 0; k < trees; ++k) { const P2 q = Spot(-h.w / 2 - 4, h.w / 2 + 4, h.d / 2 + 2, h.d / 2 + 11); const double high = r.Range(5.5, 9.5), turn = r.Range(0, 6); Out(Thing::Tree, q, turn, .36, .36, high); }
      const int n = 3 + r.Int(4);
      for (int k = 0; k < n; ++k) {
        const P2 q = Spot(-h.w / 2 - 2, h.w / 2 + 2, h.d / 2 + 1.6, h.d / 2 + 8);
        const double turn = r.Range(0, 2 * kPi);
        const int what = r.Int(8);
        if (what < 2) { if (Out(Thing::GardenTable, q, turn, 1.0, 1.0, .72)) for (int c = 0; c < 4; ++c) { const double a = turn + c * kPi / 2; if (r.Chance(.8)) Out(Thing::GardenChair, q + P2{std::cos(a), std::sin(a)} * .95, a + kPi / 2, .5, .5, .85); } }
        else if (what == 2) Out(Thing::Washing, q, turn, 3.2, .3, 1.9);
        else if (what == 3) Out(Thing::Grill, q, turn, .6, .6, .95);
        else if (what == 4) Out(Thing::Swing, q, turn, 2.6, 1.3, 2.1);
        else if (what == 5) Out(Thing::Statue, q, turn, .4, .4, 1.1);
        else Out(Thing::Bush, q, turn, 1.1, .95, 1.1);
      }
    }
    for (size_t k = 0; k < L.swings.size(); ++k) {
      const double a = grounds[k];
      const P2 u{std::cos(a), std::sin(a)}, v = plan::Left(u), m = L.swings[k];
      for (double s : {-4.6, 0.0, 4.6}) Out(Thing::Swing, m + u * s + v * 2.4, a, 2.6, 1.3, 2.1);
      for (double s : {-3.0, 3.0}) Out(Thing::GardenTable, m + u * s - v * 3.6, a, 1.0, 1.0, .72);
      Out(Thing::Statue, m - v * 1.2, a, .4, .4, 1.1);
    }
    for (int t = 0; t < 5200; ++t) { // wherever there is room
      const double x = r.Range(9, kSide - 9), z = r.Range(9, kSide - 9), turn = r.Range(0, 6), high = r.Range(5.5, 11);
      const bool tree = r.Chance(.45);
      if (L.map.Clear({x, z}, 1.4) < 1.3) continue;
      if (tree) Out(Thing::Tree, {x, z}, turn, .38, .38, high); else Out(Thing::Bush, {x, z}, turn, 1.1, .95, 1.0);
    }
  }
  void Inside() {
    Panes();
    F.Hold(plan::Oblong({L.start.x, L.start.z}, 2, 2, 0));
    const P2 in{std::cos(L.door.turn), std::sin(L.door.turn)}, b{L.latch.x, L.latch.z};
    F.Hold(plan::Strip(b, b + in * 2.4, 1.6));
    for (const kit::Room& o : K.rooms) {
      if (F.Walls(o.shape).empty()) continue;
      const Lot& l = o.lot;
      const double w = l.W(), d = l.D(), area = w * d;
      const int s = o.shape;
      switch (o.kind) {
        case Hall:
          if (r.Chance(.45)) Tall(Thing::Stair, .95, 2.6, 2.3, s, true);
          if (r.Chance(.75)) Against(Thing::Shelf, .8, .34, 1.0, s);
          if (r.Chance(.4)) Against(Thing::SideTable, .44, .44, .60, s, true);
          if (r.Chance(.4)) Against(Thing::Pot, .4, .4, 1.0, s, true);
          if (r.Chance(.3)) Tall(Thing::Clock, .46, .3, 2.0, s);
          break;
        case Living: {
          Against(Thing::Sofa, 1.9, .85, .8, s);
          Against(Thing::Tv, 1.1, .45, 1.05, s);
          if (area > 12) Against(Thing::Armchair, .85, .82, .85, s, true);
          Put(Thing::Table, l.Mid(), l.turn, 1.0, .6, .42, s);
          if (r.Chance(.7)) Tall(Thing::Shelf, 1.1, .36, 1.9, s);
          if (r.Chance(.6)) Against(Thing::Floorlamp, .36, .36, 1.6, s, true);
          if (r.Chance(.5)) Against(Thing::Pot, .4, .4, 1.0, s, true);
          if (area > 14) Against(Thing::Sideboard, 1.5, .44, .86, s);
          if (r.Chance(.6)) Against(Thing::SideTable, .46, .46, .60, s, true);
          if (area > 20) Tall(Thing::Shelf, 1.1, .36, 1.9, s);
          break;
        }
        case Kitchen: {
          Against(Thing::Sink, 1.6, .6, .9, s);
          Against(Thing::Cooker, .6, .6, .9, s);
          Tall(Thing::Fridge, .66, .66, 1.75, s, true);
          if (r.Chance(.6)) Against(Thing::Sink, 1.2, .6, .9, s);
          if (area > 9 && Put(Thing::Table, l.Mid(), l.turn, 1.2, .8, .74, s))
            for (double e : {-1.0, 1.0}) for (double u : {-.3, .3}) if (r.Chance(.8)) Put(Thing::Chair, l.Mid() + l.U() * u + plan::Left(l.U()) * (e * .72), l.turn + (e > 0 ? 0 : kPi), .42, .44, .88, s);
          break;
        }
        case Bedroom:
          Against(Thing::Bed, r.Chance(.6) ? 1.5 : 1.0, 2.0, .6, s);
          Tall(Thing::Wardrobe, 1.2, .58, 2.0, s);
          if (r.Chance(.6)) Against(Thing::Shelf, .5, .4, .55, s);
          if (r.Chance(.4)) Against(Thing::Chair, .42, .44, .88, s);
          if (r.Chance(.7)) Tall(Thing::Dresser, 1.0, .48, .84, s);
          if (r.Chance(.35)) Against(Thing::Basket, .46, .40, .60, s, true);
          if (r.Chance(.3)) Against(Thing::Cartons, .6, .5, .8, s, true);
          break;
        case Bath:
          Against(Thing::Tub, 1.6, .72, .58, s, true);
          Against(Thing::Basin, .55, .45, .88, s);
          if (r.Chance(.7)) Against(Thing::Basket, .46, .40, .60, s, true);
          break;
        case Store:
          for (int k = 1 + r.Int(3); k > 0; --k) Against(Thing::Cartons, .7, .5, .95, s, true);
          for (int k = 2 + r.Int(4); k > 0; --k) { const double a = r.Range(.4, .8), h = r.Range(.35, .9); Against(Thing::Box, a, .5, h, s); }
          if (r.Chance(.6)) Tall(Thing::Shelf, 1.1, .4, 1.9, s);
          break;
        case Odd: Odds(o); break;
        default: break;
      }
    }
  }
  /** A room where somebody meant well. */
  void Odds(const kit::Room& o) {
    const Lot& l = o.lot;
    const double w = l.W(), d = l.D();
    const int what = r.Int(6);
    const auto Grid = [&](double step, const auto& put) { for (double v = l.v0 + .75; v < l.v1 - .5; v += step) for (double u = l.u0 + .75; u < l.u1 - .5; u += step) put(l.At(u, v)); };
    if (what == 0) Grid(1.25, [&](P2 q) { Put(Thing::Tv, q, l.turn, 1.0, .45, 1.05, o.shape); });
    else if (what == 1) Grid(.95, [&](P2 q) { Put(Thing::Chair, q, l.turn, .42, .44, .88, o.shape); });
    else if (what == 2) Put(Thing::Tree, l.Mid(), 0, .3, .3, 2.3, o.shape);
    else if (what == 3) for (int k = 0; k < 6; ++k) Tall(Thing::Clock, .46, .3, 2.0, o.shape);
    else if (what == 4) { for (int k = 0; k < 4; ++k) Against(Thing::Bed, 1.0, 2.0, .6, o.shape); }
    else for (int k = 0; k < 12; ++k) { const double x = r.Range(.15, .85), z = r.Range(.15, .85), a = r.Range(0, 6); Put(Thing::Floorlamp, l.At(l.u0 + w * x, l.v0 + d * z), a, .36, .36, 1.6, o.shape); }
  }

  /** What stands before one of two like houses stands before the other as well, or before neither. */
  void Alike() {
    std::vector<uint8_t> gone(L.map.props.size(), 0);
    std::vector<std::vector<std::pair<P2, size_t>>> of(L.houses.size());
    const auto Counts = [](int kind) { return kind == static_cast<int>(Thing::Bush) || kind == static_cast<int>(Thing::Bin) || kind == static_cast<int>(Thing::Porchpost) || kind == static_cast<int>(Thing::Washing) || kind == static_cast<int>(Thing::Rail); };
    for (size_t i = 0; i < L.houses.size(); ++i) {
      const House& h = L.houses[i];
      if (h.twin < 0) continue;
      const P2 e{std::cos(h.turn), std::sin(h.turn)};
      for (size_t k = 0; k < L.map.props.size(); ++k) {
        const plan::Prop& p = L.map.props[k];
        const P2 d = P2{p.x, p.z} - h.at;
        if (Counts(p.kind) && std::abs(plan::Dot(d, e)) < h.w / 2 + .5 && std::abs(plan::Cross(e, d)) < h.d / 2 + 5) of[i].push_back({{plan::Dot(d, e), plan::Cross(e, d)}, k});
      }
    }
    for (size_t i = 0; i < L.houses.size(); ++i) if (L.houses[i].twin >= 0) for (const auto& a : of[i]) {
      bool other = false;
      for (const auto& b : of[static_cast<size_t>(L.houses[i].twin)]) other = other || (L.map.props[a.second].kind == L.map.props[b.second].kind && plan::Length(a.first - b.first) < .03);
      if (!other && !(L.map.props[a.second].kind == static_cast<int>(Thing::Rail) && L.houses[static_cast<size_t>(L.houses[i].twin)].differs == 3)) gone[a.second] = 1;
    }
    size_t kept = 0;
    for (size_t k = 0; k < gone.size(); ++k) if (!gone[k]) L.map.props[kept++] = L.map.props[k];
    L.map.props.resize(kept);
    // signs and letter boxes that had to go are gone from their lists too
    std::vector<Post> posts;
    std::vector<Letterbox> boxes;
    L.boxOf.assign(L.houses.size(), -1);
    for (plan::Prop& p : L.map.props) {
      if (p.kind == static_cast<int>(Thing::Signpost)) { posts.push_back(L.posts[p.look]); p.look = static_cast<uint32_t>(posts.size()) - 1; }
      if (p.kind == static_cast<int>(Thing::Letterbox)) { boxes.push_back(L.boxes[p.look]); p.look = static_cast<uint32_t>(boxes.size()) - 1; L.boxOf[static_cast<size_t>(boxes.back().house)] = static_cast<int>(p.look); }
    }
    L.posts = posts;
    L.boxes = boxes;
  }

  // ---------------------------------------------------------------- windows
  /** Where a house may have a window: the k-th along a side, on a floor. */
  struct Spot_ { P2 at; double t = 0, wide = 1; uint32_t x = 0; bool any = false; };
  static int Across(const House& h, int f) { return std::max(1, static_cast<int>((f < 2 ? h.w : h.d) / 2.9)); }
  static Spot_ SpotOf(const House& h, int f, int floor, int k) {
    const double l = f < 2 ? h.w : h.d;
    Spot_ s;
    s.t = -l / 2 + l * (k + .5) / Across(h, f);
    s.wide = .8 + .5 * (((h.look >> 11) + static_cast<uint32_t>(f)) & 1u);
    s.x = Hash(h.look, static_cast<uint32_t>(f * 64 + floor * 16 + k), 71);
    s.any = s.x % 100u >= (f < 2 ? 10u : 22u);
    s.at = f == Front ? At(h, s.t, -h.d / 2) : f == Back ? At(h, s.t, h.d / 2) : f == West ? At(h, -h.w / 2, s.t) : At(h, h.w / 2, s.t);
    return s;
  }
  /** Nobody puts a wardrobe before a window: the windows on the ground, by x, from inside. */
  struct Pane_ { P2 at, n; double half = 0; };
  std::vector<Pane_> panes;
  void Panes() {
    for (const House& h : L.houses)
      for (int f = 0; f < 4; ++f) for (int k = 0; !h.joined[f] && k < Across(h, f); ++k) {
        const Spot_ s = SpotOf(h, f, 0, k);
        const P2 n = Normal(h, static_cast<Face>(f));
        if (s.any) panes.push_back({s.at - n * kOutWall, n * -1, s.wide / 2});
      }
    std::sort(panes.begin(), panes.end(), [](const Pane_& a, const Pane_& b) { return a.at.x < b.at.x; });
  }
  bool Covers(const Poly& foot) const {
    const double x = (foot[0].x + foot[2].x) / 2;
    auto k = std::lower_bound(panes.begin(), panes.end(), x - 2.5, [](const Pane_& p, double v) { return p.at.x < v; });
    for (; k != panes.end() && k->at.x < x + 2.5; ++k) if (kit::Fronts(foot, k->at, k->n, k->half)) return true;
    return false;
  }
  /** As Against, for what is taller than a window sill. */
  bool Tall(Thing kind, double w, double d, double h, int shape, bool corner = false) {
    F.unfit = [this](const Poly& foot) { return Covers(foot); };
    const bool put = Against(kind, w, d, h, shape, corner);
    F.unfit = nullptr;
    return put;
  }
  void Windows() {
    for (size_t i = 0; i < L.houses.size(); ++i) {
      const House& h = L.houses[i];
      std::vector<std::pair<int, double>> doors; // side, along it
      doors.push_back({Front, h.doorU});
      doors.push_back({Back, h.backU});
      if (h.garage) doors.push_back({Front, h.garageU});
      for (const Opening& o : L.openings) if (o.house == static_cast<int>(i)) for (int f = 0; f < 4; ++f) {
        const P2 n = Normal(h, static_cast<Face>(f)), q = o.a - h.at;
        if (std::abs(std::abs(plan::Dot(n, o.n)) - 1) < .01 && std::abs(plan::Dot(q, n) - (f < 2 ? h.d : h.w) / 2) < .4) { const P2 e = f < 2 ? P2{std::cos(h.turn), std::sin(h.turn)} : plan::Left(P2{std::cos(h.turn), std::sin(h.turn)}); doors.push_back({f, plan::Dot(q, e)}); }
      }
      for (int f = 0; f < 4; ++f) {
        if (h.joined[f]) continue;
        for (int floor = 0; floor < h.storeys; ++floor)
          for (int k = 0; k < Across(h, f); ++k) {
            const Spot_ spot = SpotOf(h, f, floor, k);
            const double t = spot.t, wide = spot.wide;
            const uint32_t x = spot.x;
            if (!spot.any) continue;
            bool clash = false;
            if (!floor) for (const auto& o : doors) clash = clash || (o.first == f && std::abs(o.second - t) < wide / 2 + (h.garage && std::abs(o.second - h.garageU) < .01 && f == Front ? 1.55 : .72));
            if (clash) continue;
            Window win;
            win.n = Normal(h, static_cast<Face>(f));
            win.at = spot.at;
            win.w = wide;
            win.h = 1.15;
            win.y = floor ? 4.3 : 1.55;
            win.look = static_cast<int>(x >> 8 & 1023);
            win.lit = (x >> 18) % 100u < (h.open ? 12u : 17u);
            win.house = static_cast<int>(i);
            const int room = floor ? -1 : L.map.FloorAt(win.at - win.n * .5);
            if (room >= 0) win.lit = lit[static_cast<size_t>(room)];
            if (h.differs == 1 && f == Front && !floor) { if (!skipped) { skipped = true; continue; } }
            if (h.differs == 4 && f == Front && !floor && !turned) { win.lit = !win.lit; turned = true; }
            L.windows.push_back(win);
          }
      }
      skipped = turned = false;
    }
    // the same light in both of the pair
    std::vector<size_t> of[2];
    for (size_t k = 0; k < L.windows.size(); ++k) for (int s : {0, 1}) if (L.windows[k].house == (s ? L.out : L.in)) of[s].push_back(k);
    for (size_t k = 0; k < std::min(of[0].size(), of[1].size()); ++k) L.windows[of[1][k]].lit = L.windows[of[0][k]].lit;
  }
  bool skipped = false, turned = false;
  std::vector<uint8_t> lit; // by shape: a lamp burns there

  void Sort() {
    const auto HouseAt = [&](P2 q) {
      for (int k : blocks.Near({q, q, q}, 1)) {
        const int o = houseOf[static_cast<size_t>(k)];
        if (o >= 0 && plan::Inside(Foot(L.houses[static_cast<size_t>(o)], .05), q)) return o;
      }
      for (size_t k = 0; k < L.houses.size(); ++k) if (L.houses[k].grown >= 0 && plan::Inside(Foot(L.houses[k], .01), q)) return static_cast<int>(k);
      return -1;
    };
    const auto Record = [&](P2 a, P2 b, P2 n, double w, double h) {
      Opening o;
      o.a = a;
      o.b = b;
      o.n = n;
      o.w = w;
      o.h = h;
      const int from = KindAt(a - n * .2), to = KindAt(b + n * .2);
      o.from = from >= 0 ? from : Lawn;
      o.to = to >= 0 ? to : Lawn;
      if (Outdoors(o.from) != Outdoors(o.to)) {
        if (Outdoors(o.to)) { std::swap(o.a, o.b); std::swap(o.from, o.to); o.n = n * -1; } // from outside into the house
        o.house = HouseAt((o.a + o.b) * .5);
      }
      L.openings.push_back(o);
    };
    for (const kit::Gap& g : F.Doorways()) Record(g.a, g.b, g.n, g.w, L.map.shapes[static_cast<size_t>(g.shape)].height);
    for (const DoorOut* d : {&L.door, &L.latch}) { const P2 in{std::cos(d->turn), std::sin(d->turn)}, a{d->x, d->z}; Record(a, a + in * (d == &L.door ? .34 : kOutWall), in, d->w, d->h); }
    lit.assign(L.map.shapes.size(), 0);
    for (const plan::Lamp& p : L.map.lamps) if (p.zone == 3) lit[static_cast<size_t>(p.shape)] = 1;
    Windows();
    // fences as they are left: the runs of each that are still solid
    for (Fence f : raw) {
      const P2 e = plan::Unit(f.b - f.a);
      const auto goes_on = [&](P2 end, P2 way) { // straight on, as the next one
        for (const Fence& g : raw) {
          if (std::abs(g.thick - f.thick) > .01) continue;
          const bool a = plan::Length(g.a - end) < .01, b = plan::Length(g.b - end) < .01;
          if (a != b && plan::Dot(plan::Unit(a ? g.b - g.a : g.a - g.b), way) > .9998) return true;
        }
        return false;
      };
      const double before = goes_on(f.a, e * -1) ? 0 : f.thick / 2, after = goes_on(f.b, e) ? 0 : f.thick / 2;
      f.a = f.a - e * before; // they were laid as much longer
      f.b = f.b + e * after;
      const double l = plan::Length(f.b - f.a);
      const auto Keep = [&](double t0, double t1) {
        Fence c = f;
        c.a = f.a + e * t0;
        c.b = f.a + e * t1;
        const P2 side = plan::Left(e) * (f.thick / 2 + .06);
        bool seen = t1 - t0 > .12 && t1 - t0 < .5;
        for (double t = t0 + .1; t < t1 && !seen; t += .3) seen = L.map.FloorAt(f.a + e * t + side) >= 0 || L.map.FloorAt(f.a + e * t - side) >= 0; // not what lies behind the hedge at the edge
        if (seen) L.fences.push_back(c);
      };
      const auto Solid = [&](double t) { return L.map.FloorAt(f.a + e * t) < 0; };
      double from = Solid(.001) ? 0 : -1;
      const int n = std::max(2, static_cast<int>(l / .1));
      for (int k = 1; k <= n; ++k) {
        const double t = std::min(l - .001, l * k / n), was = std::max(.001, l * (k - 1) / n);
        const bool now = Solid(t);
        if (now == (from >= 0)) continue;
        double lo = was, hi = t;
        for (int q = 0; q < 24; ++q) { const double m = (lo + hi) / 2; (Solid(m) == now ? hi : lo) = m; }
        if (now) from = hi;
        else { Keep(from, hi); from = -1; }
      }
      if (from >= 0) Keep(from, l);
    }
    for (size_t k = 0; k < L.fences.size(); ++k) { // the lowest seat none of those it meets has
      Fence& f = L.fences[k];
      unsigned taken = 0;
      for (size_t o = 0; o < k; ++o) if (plan::SegmentsDistance(f.a, f.b, L.fences[o].a, L.fences[o].b) < f.thick / 2 + L.fences[o].thick / 2 + .05) taken |= 1u << L.fences[o].seat;
      while (f.seat < 31 && taken >> f.seat & 1) ++f.seat;
    }
    L.dressing.assign(L.map.chunks.size(), {});
    const auto Of = [&](P2 q) -> Dressing& {
      const int i = std::min(L.map.cols - 1, std::max(0, static_cast<int>(q.x / plan::kChunk))), j = std::min(L.map.rows - 1, std::max(0, static_cast<int>(q.z / plan::kChunk)));
      return L.dressing[static_cast<size_t>(j) * static_cast<size_t>(L.map.cols) + static_cast<size_t>(i)];
    };
    for (size_t k = 0; k < L.houses.size(); ++k) { Dressing& d = Of(L.houses[k].at); d.houses.push_back(static_cast<int>(k)); L.houses[k].chunk = static_cast<int>(&d - L.dressing.data()); }
    for (size_t k = 0; k < L.windows.size(); ++k) L.dressing[static_cast<size_t>(L.houses[static_cast<size_t>(L.windows[k].house)].chunk)].windows.push_back(static_cast<int>(k));
    for (size_t k = 0; k < L.openings.size(); ++k) Of((L.openings[k].a + L.openings[k].b) * .5).openings.push_back(static_cast<int>(k));
    Wires();
    for (size_t k = 0; k < L.wires.size(); ++k) Of({(L.wires[k].a.x + L.wires[k].b.x) / 2, (L.wires[k].a.z + L.wires[k].b.z) / 2}).wires.push_back(static_cast<int>(k));
    for (size_t k = 0; k < L.fences.size(); ++k) Of((L.fences[k].a + L.fences[k].b) * .5).fences.push_back(static_cast<int>(k));
    for (size_t k = 0; k < L.sheds.size(); ++k) Of(L.sheds[k].at).sheds.push_back(static_cast<int>(k));
    for (size_t k = 0; k < L.posts.size(); ++k) Of(L.posts[k].at).posts.push_back(static_cast<int>(k));
    for (size_t k = 0; k < L.boxes.size(); ++k) Of(L.boxes[k].at).boxes.push_back(static_cast<int>(k));
    for (const kit::Room& o : K.rooms) L.rooms += L.map.FloorAt(o.lot.Mid()) >= 0 && !F.Walls(o.shape).empty();
  }
};

} // namespace

bool Build(Level& level, uint32_t seed) {
  level = Level{};
  level.seed = seed;
  level.map.w = level.map.d = kSide;
  Builder b(level, Hash(seed, 6, 611));
  b.AddZone(0);
  b.Streets();
  b.Ground();
  b.LayStreets();
  b.Giants();
  if (!b.Pairs()) return false;
  b.Playgrounds();
  b.Rows();
  b.Behind();
  b.Plots();
  b.Rim();
  b.Sheds();
  b.LayFences();
  b.Breaks();
  b.Paths();
  b.Insides();
  for (const Shed& s : level.sheds) b.K.kept.push_back(plan::Oblong(s.at, s.w + .1, s.d + .1, s.turn)); // no gap in a fence leads into a shed
  b.K.Join(Doorway, HighOf(Doorway), [&](const kit::Space& x, const kit::Space& y, const Kit&) { return b.RuleOf(x, y); });
  b.Heights();
  b.TheDoors();
  b.F.Begin();
  if (!b.Signs()) return false;
  b.Lamps();
  b.Outside();
  b.Inside();
  const House& in = level.houses[static_cast<size_t>(level.in)];
  const House& out = level.houses[static_cast<size_t>(level.out)];
  const std::vector<P2> need{{level.start.x, level.start.z}, At(in, in.doorU, -in.d / 2 - .8), At(out, out.doorU, -out.d / 2 - .8), At(in, in.backU, in.d / 2 + .7), At(in, in.doorU, -in.d / 2 + .9)};
  if (!b.F.ClearWays(need, 5, -1)) return false;
  b.Alike();
  if (level.boxOf[static_cast<size_t>(level.in)] < 0 || level.boxOf[static_cast<size_t>(level.out)] < 0) return false;
  level.map.Group();
  b.Sort();
  return true;
}

uint32_t Print(const Level& level) {
  uint32_t h = Hash(level.seed, static_cast<uint32_t>(level.map.lamps.size()), static_cast<uint32_t>(level.boxes.size()));
  for (const Letterbox& b : level.boxes) h = Hash(h, static_cast<uint32_t>(std::lround(b.at.x * 20)), static_cast<uint32_t>(std::lround(b.at.z * 20)));
  for (const House& o : level.houses) h = Hash(h, static_cast<uint32_t>(std::lround(o.at.x * 20)), static_cast<uint32_t>(std::lround(o.at.z * 20)));
  return h;
}

// ------------------------------------------------------------------ letter boxes
V3 PlaceOf(const Level& level, int box) { const Letterbox& b = level.boxes[static_cast<size_t>(box)]; return {b.at.x, kBoxHigh, b.at.z}; }

namespace {
/** How far off a line of sight a point lies, 1e9 when out of reach. */
double Aside(V3 eye, V3 look, V3 at, double reach) {
  const V3 d{at.x - eye.x, at.y - eye.y, at.z - eye.z};
  const double far2 = d.x * d.x + d.y * d.y + d.z * d.z, ahead = d.x * look.x + d.y * look.y + d.z * look.z;
  return far2 > reach * reach || ahead <= 0 ? 1e9 : std::sqrt(std::max(0.0, far2 - ahead * ahead));
}
} // namespace

int AimedAt(const Level& level, V3 eye, V3 look) {
  int best = -1;
  double least = .34;
  for (size_t k = 0; k < level.boxes.size(); ++k) {
    if (std::abs(level.boxes[k].at.x - eye.x) > 2.2 || std::abs(level.boxes[k].at.z - eye.z) > 2.2) continue;
    const double off = Aside(eye, look, PlaceOf(level, static_cast<int>(k)), 2.0);
    if (off < least) { least = off; best = static_cast<int>(k); }
  }
  return best;
}

void Turn(const Level& level, State& state, int box) {
  if (box < 0 || box >= static_cast<int>(level.boxes.size())) return;
  state.up.resize(level.boxes.size(), 0);
  const uint8_t now = state.up[static_cast<size_t>(box)] ? 0 : 1;
  state.up[static_cast<size_t>(box)] = now;
  const int house = level.boxes[static_cast<size_t>(box)].house;
  if (house == level.in || house == level.out) { const int other = level.boxOf[static_cast<size_t>(house == level.in ? level.out : level.in)]; if (other >= 0) state.up[static_cast<size_t>(other)] = now; }
}

// ------------------------------------------------------------------ front doors
int DoorAimedAt(const Level& level, V3 eye, V3 look) {
  int best = -1;
  double least = .55;
  for (size_t k = 0; k < level.houses.size(); ++k) {
    const House& h = level.houses[k];
    if (h.grown >= 0 || std::abs(h.at.x - eye.x) > 13 || std::abs(h.at.z - eye.z) > 13) continue;
    const bool pair = static_cast<int>(k) == level.in || static_cast<int>(k) == level.out;
    if (h.open && !pair) continue; // stands open
    const P2 q = At(h, h.doorU, -h.d / 2);
    if (plan::Dot(P2{eye.x, eye.z} - q, Normal(h, Front)) < 0) continue;
    const double off = Aside(eye, look, {q.x, 1.15, q.z}, 2.2);
    if (off < least) { least = off; best = static_cast<int>(k); }
  }
  return best;
}
bool LatchAimedAt(const Level& level, V3 eye, V3 look) {
  const P2 in{std::cos(level.latch.turn), std::sin(level.latch.turn)}, q = P2{level.latch.x, level.latch.z} + in * kOutWall;
  return plan::Dot(P2{eye.x, eye.z} - q, in) > 0 && Aside(eye, look, {q.x, 1.15, q.z}, 2.2) < .55;
}

bool PastDoor(const Level& level, double x, double z) {
  const P2 in{std::cos(level.door.turn), std::sin(level.door.turn)}, d = P2{x, z} - P2{level.door.x, level.door.z};
  return plan::Dot(d, in) > 1.6 && plan::Dot(d, in) < 7 && std::abs(plan::Cross(in, d)) < 1.4;
}

} // namespace suburb
} // namespace yr
