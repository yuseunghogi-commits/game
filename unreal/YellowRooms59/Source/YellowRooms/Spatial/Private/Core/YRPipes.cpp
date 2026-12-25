#include "Core/YRPipes.h"

#include "Core/YRRng.h"
#include "YRPlanKit.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <queue>

namespace yr {
namespace pipes {

using plan::P2;
using plan::Poly;
using plan::Shape;

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kPx = 0.25; // cell of the working raster
constexpr double kRing = 0.30; // thickness of a room's own wall
constexpr double kDoorHigh = 2.1;

struct Habit { double step, width, small, large, height; };
const Habit& HabitOf(int kind) {
  static const Habit h[] = {{8, 2, 0, 0, 2.6}, {9.5, 2.3, 9, 17, 3.5}, {10, 2.2, 8, 16, 3.8}, {5.6, 1.5, 4, 7, 2.6}, {7.6, 1.9, 4, 10, 2.7}, {7, 2.3, 5, 10, 3.0}};
  return h[kind];
}

/** What lies where while the level is being laid out: solid or open, painted in the shapes' own order. */
struct Raster {
  int n;
  std::vector<uint8_t> open; // 0 solid, otherwise 1 + kind
  explicit Raster(double size) : n(static_cast<int>(size / kPx)), open(static_cast<size_t>(n) * n, 0) {}
  int Cell(P2 q) const {
    const int i = static_cast<int>(std::floor(q.x / kPx)), j = static_cast<int>(std::floor(q.z / kPx));
    return i < 0 || j < 0 || i >= n || j >= n ? -1 : j * n + i;
  }
  uint8_t At(P2 q) const { const int c = Cell(q); return c < 0 ? 0 : open[static_cast<size_t>(c)]; }
  template <class Fn> void Over(const Poly& p, Fn fn) const {
    double x0 = 1e9, x1 = -1e9, z0 = 1e9, z1 = -1e9;
    for (P2 q : p) { x0 = std::min(x0, q.x); x1 = std::max(x1, q.x); z0 = std::min(z0, q.z); z1 = std::max(z1, q.z); }
    const int i0 = std::max(0, static_cast<int>(x0 / kPx)), i1 = std::min(n - 1, static_cast<int>(x1 / kPx));
    const int j0 = std::max(0, static_cast<int>(z0 / kPx)), j1 = std::min(n - 1, static_cast<int>(z1 / kPx));
    for (int j = j0; j <= j1; ++j) for (int i = i0; i <= i1; ++i) if (plan::Inside(p, {(i + 0.5) * kPx, (j + 0.5) * kPx})) fn(j * n + i);
  }
  void Paint(const Shape& s) { const uint8_t v = s.solid ? 0 : static_cast<uint8_t>(1 + s.kind); Over(s.p, [&](int c) { open[static_cast<size_t>(c)] = v; }); }
  /** Where someone fits through with room to spare: half a metre open each way, except for what is in `shut`. */
  std::vector<uint8_t> Passable(const std::vector<uint8_t>& shut) const {
    std::vector<uint8_t> out(open.size(), 0);
    const uint8_t* o = open.data();
    for (int c = 2 * n; c + 2 * n < static_cast<int>(open.size()); ++c)
      out[static_cast<size_t>(c)] = o[c] && o[c - 1] && o[c + 1] && o[c - 2] && o[c + 2] && o[c - n] && o[c + n] && o[c - 2 * n] && o[c + 2 * n] && o[c - n - 1] && o[c - n + 1] && o[c + n - 1] && o[c + n + 1] && !shut[static_cast<size_t>(c)];
    return out;
  }
  /** The connected parts of what is passable; area in cells by label. */
  std::vector<int> Label(std::vector<int>& area, const std::vector<uint8_t>& way) const {
    std::vector<int> of(open.size(), -1), todo;
    area.clear();
    for (size_t s = 0; s < open.size(); ++s) {
      if (!way[s] || of[s] >= 0) continue;
      const int id = static_cast<int>(area.size());
      int count = 0;
      todo.assign(1, static_cast<int>(s));
      of[s] = id;
      while (!todo.empty()) {
        const int c = todo.back();
        todo.pop_back();
        ++count;
        const int i = c % n;
        for (int k = 0; k < 4; ++k) {
          const int o = k == 0 ? (i > 0 ? c - 1 : -1) : k == 1 ? (i < n - 1 ? c + 1 : -1) : k == 2 ? c - n : c + n;
          if (o < 0 || o >= static_cast<int>(open.size()) || !way[static_cast<size_t>(o)] || of[static_cast<size_t>(o)] >= 0) continue;
          of[static_cast<size_t>(o)] = id;
          todo.push_back(o);
        }
      }
      area.push_back(count);
    }
    return of;
  }
};

struct Builder {
  Level& L;
  Rng r;
  Raster ra{kSize};
  std::vector<P2> nodes;
  std::vector<int> nodeZone;
  std::vector<std::vector<int>> at; // ways by node
  std::vector<Poly> kept;           // ground that nothing may be laid over any more
  std::vector<uint8_t> shut;        // the middles of the folded passages: not a way through on this map
  std::vector<int> part, area;      // Label's
  static constexpr int kBins = 64;
  static constexpr double kBin = kSize / kBins;
  std::vector<std::vector<int>> bins = std::vector<std::vector<int>>(kBins * kBins); // shapes by where they lie
  int main = 0;

  Builder(Level& level, uint32_t seed) : L(level), r(seed) {}

  int Lay(Poly p, int kind, int zone, double height, bool solid = false) {
    Shape s;
    s.p = std::move(p);
    s.kind = kind;
    s.zone = zone;
    s.height = height;
    s.solid = solid;
    ra.Paint(s);
    double x0 = 1e9, x1 = -1e9, z0 = 1e9, z1 = -1e9;
    for (P2 q : s.p) { x0 = std::min(x0, q.x); x1 = std::max(x1, q.x); z0 = std::min(z0, q.z); z1 = std::max(z1, q.z); }
    const auto cell = [](double c) { return std::min(kBins - 1, std::max(0, static_cast<int>(c / kBin))); };
    for (int j = cell(z0); j <= cell(z1); ++j) for (int i = cell(x0); i <= cell(x1); ++i) bins[static_cast<size_t>(j) * kBins + i].push_back(static_cast<int>(L.map.shapes.size()));
    return L.map.Add(std::move(s));
  }
  void Relabel() {
    part = ra.Label(area, ra.Passable(shut));
    main = static_cast<int>(std::max_element(area.begin(), area.end()) - area.begin());
  }
  int PartAt(P2 q) const { const int c = ra.Cell(q); return c < 0 ? -1 : part[static_cast<size_t>(c)]; }
  /** The part someone standing here, or half a step aside, is in. */
  int PartNear(P2 q) const {
    for (double d : {0.0, .25, .5, .75}) for (int k = 0; k < 8; ++k) { const int p = PartAt(q + P2{std::cos(k * kPi / 4), std::sin(k * kPi / 4)} * d); if (p >= 0) return p; }
    return -1;
  }
  bool AllSolid(const Poly& p) const { bool ok = true; ra.Over(p, [&](int c) { ok &= !ra.open[static_cast<size_t>(c)]; }); return ok; }

  // ---------------------------------------------------------------- districts and tunnels
  void Districts() {
    const int order[] = {Boiler, Electric, Tank, Store, Brick};
    const double turns[] = {0, 0, 15, 22, 30, 37, -15, -25};
    for (int i = 0; i < 5; ++i)
      for (int j = 0; j < 4; ++j) {
        Zone z;
        z.x = (i + .5 + r.Range(-.3, .3)) * kSize / 5;
        z.z = (j + .5 + r.Range(-.3, .3)) * kSize / 4;
        z.kind = order[(i * 2 + j * 3 + r.Int(2)) % 5];
        z.turn = turns[r.Int(8)] * kPi / 180;
        z.width = HabitOf(z.kind).width;
        z.step = HabitOf(z.kind).step;
        z.warm = ((i + j) & 1) != 0;
        L.zones.push_back(z);
      }
  }
  /** The district a point lies in, and by how much. The borders wander. */
  int ZoneAt(P2 q, double* lead = nullptr) const {
    int best = 0;
    double d0 = 1e18, d1 = 1e18;
    for (size_t k = 0; k < L.zones.size(); ++k) {
      const double d = std::hypot(q.x - L.zones[k].x, q.z - L.zones[k].z) + 9 * std::sin(q.x / 19 + k) + 9 * std::sin(q.z / 23 + 2.0 * k);
      if (d < d0) { d1 = d0; d0 = d; best = static_cast<int>(k); } else d1 = std::min(d1, d);
    }
    if (lead) *lead = d1 - d0;
    return best;
  }
  void AddWay(int a, int b, double w, int zone) {
    Way y;
    y.a = nodes[static_cast<size_t>(a)];
    y.b = nodes[static_cast<size_t>(b)];
    y.na = a;
    y.nb = b;
    y.w = w;
    y.zone = zone;
    at[static_cast<size_t>(a)].push_back(static_cast<int>(L.ways.size()));
    at[static_cast<size_t>(b)].push_back(static_cast<int>(L.ways.size()));
    L.ways.push_back(y);
  }
  void Tunnels() {
    const int dirs[8][2] = {{1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1}};
    for (size_t k = 0; k < L.zones.size(); ++k) {
      const Zone& z = L.zones[k];
      const int g = static_cast<int>(105 / z.step), wide = 2 * g + 1;
      const P2 u{std::cos(z.turn), std::sin(z.turn)}, v = plan::Left(u);
      std::vector<int> id(static_cast<size_t>(wide) * wide, -1);
      std::vector<std::pair<int, int>> cell;
      const int first = static_cast<int>(nodes.size());
      auto Id = [&](int i, int j) { return i < -g || j < -g || i > g || j > g ? -1 : id[static_cast<size_t>(j + g) * wide + i + g]; };
      for (int j = -g; j <= g; ++j)
        for (int i = -g; i <= g; ++i) {
          const P2 q = P2{z.x, z.z} + u * (i * z.step) + v * (j * z.step);
          double lead = 0;
          if (q.x < 6 || q.z < 6 || q.x > kSize - 6 || q.z > kSize - 6 || ZoneAt(q, &lead) != static_cast<int>(k) || lead < 2.6 || r.Chance(.06)) continue;
          id[static_cast<size_t>(j + g) * wide + i + g] = static_cast<int>(nodes.size());
          nodes.push_back(q);
          nodeZone.push_back(static_cast<int>(k));
          cell.push_back({i, j});
          at.push_back({});
        }
      const int count = static_cast<int>(nodes.size()) - first;
      std::vector<uint8_t> used(static_cast<size_t>(count) * 8, 0), seen(static_cast<size_t>(count), 0);
      std::vector<int> degree(static_cast<size_t>(count), 0);
      auto Has = [&](int a, int d) { return a >= 0 && used[static_cast<size_t>(a - first) * 8 + d]; };
      auto Can = [&](int a, int d) { // no two diagonals across each other
        const auto [i, j] = cell[static_cast<size_t>(a - first)];
        const int b = Id(i + dirs[d][0], j + dirs[d][1]);
        if (b < 0 || Has(a, d)) return -1;
        if (d & 1) { const int o = Id(i + dirs[d][0], j); if (o >= 0 && Has(o, dirs[d][0] > 0 ? (dirs[d][1] > 0 ? 3 : 5) : (dirs[d][1] > 0 ? 1 : 7))) return -1; }
        return b;
      };
      auto Link = [&](int a, int d, int b) {
        used[static_cast<size_t>(a - first) * 8 + d] = used[static_cast<size_t>(b - first) * 8 + ((d + 4) & 7)] = 1;
        ++degree[static_cast<size_t>(a - first)];
        ++degree[static_cast<size_t>(b - first)];
        AddWay(a, b, z.width, static_cast<int>(k)); // one width throughout: walls and pipes run on without a step
      };
      // a tangle that keeps turning, without a loop
      for (int s = first; s < first + count; ++s) {
        if (seen[static_cast<size_t>(s - first)]) continue;
        seen[static_cast<size_t>(s - first)] = 1;
        std::vector<std::pair<int, int>> trail{{s, -1}};
        while (!trail.empty()) {
          const auto [a, came] = trail.back();
          int pick = -1, to = -1;
          double least = 1e9;
          for (int d = 0; d < 8; ++d) {
            const int b = Can(a, d);
            if (b < 0 || seen[static_cast<size_t>(b - first)]) continue;
            const int turn = came < 0 ? 0 : std::min((d - came) & 7, (came - d) & 7);
            const double cost = r() + (turn > 1 ? .55 : 0) + (turn ? .05 : 0);
            if (cost < least) { least = cost; pick = d; to = b; }
          }
          if (pick < 0) { trail.pop_back(); continue; }
          Link(a, pick, to);
          seen[static_cast<size_t>(to - first)] = 1;
          trail.push_back({to, pick});
        }
      }
      // a few loops, mostly where it would come to a dead end
      for (int a = first; a < first + count; ++a)
        for (int d = 0; d < 8; ++d) { const int b = Can(a, d); if (b >= 0 && r.Chance(degree[static_cast<size_t>(a - first)] < 2 ? .34 : .035)) Link(a, d, b); }
    }
    // from one district into the next: one way through, seldom two
    std::map<std::pair<int, int>, std::vector<std::pair<int, int>>> seams;
    std::map<std::pair<int, int>, std::vector<int>> grid;
    for (size_t k = 0; k < nodes.size(); ++k) grid[{static_cast<int>(nodes[k].x / 12), static_cast<int>(nodes[k].z / 12)}].push_back(static_cast<int>(k));
    for (size_t k = 0; k < nodes.size(); ++k) {
      const int i = static_cast<int>(nodes[k].x / 12), j = static_cast<int>(nodes[k].z / 12);
      for (int dj = -1; dj <= 1; ++dj)
        for (int di = -1; di <= 1; ++di) {
          const auto it = grid.find({i + di, j + dj});
          if (it == grid.end()) continue;
          for (int o : it->second) {
            if (nodeZone[static_cast<size_t>(o)] <= nodeZone[k]) continue;
            const double d = plan::Length(nodes[static_cast<size_t>(o)] - nodes[k]);
            if (d > 2.5 && d < 11.5) seams[{nodeZone[k], nodeZone[static_cast<size_t>(o)]}].push_back({static_cast<int>(k), o});
          }
        }
    }
    for (const auto& s : seams) for (int t = r.Chance(.25) ? 2 : 1; t > 0; --t) { const auto e = s.second[static_cast<size_t>(r.Int(static_cast<int>(s.second.size())))]; AddWay(e.first, e.second, 1.7, s.first.first); }

    for (const Way& y : L.ways) Lay(plan::Strip(y.a, y.b, y.w), Tunnel, y.zone, kTunnelHeight);
    for (size_t k = 0; k < nodes.size(); ++k) {
      double w = 0;
      for (int y : at[k]) w = std::max(w, L.ways[static_cast<size_t>(y)].w);
      if (w > 0) Lay(plan::Regular(nodes[k], w / 2, 8, L.zones[static_cast<size_t>(nodeZone[k])].turn), Tunnel, nodeZone[k], kTunnelHeight);
    }
  }

  // ---------------------------------------------------------------- rooms
  bool Free(const Poly& p) const { for (const Poly& k : kept) if (plan::Meet(p, k, 0)) return false; return true; }
  void Rooms() {
    for (int t = 0; t < 9000 && L.rooms.size() < 340; ++t) {
      const P2 near{r.Range(14, kSize - 14), r.Range(14, kSize - 14)};
      const int k = ZoneAt(near);
      const Zone& z = L.zones[static_cast<size_t>(k)];
      const Habit& h = HabitOf(z.kind);
      // its walls stand between the tunnels that run along them, never halfway into one
      const bool slant = r.Chance(1.0 / 3);
      const double turn = z.turn + (slant ? kPi / 4 : 0), step = slant ? z.step / std::sqrt(2.0) : z.step;
      const P2 u{std::cos(turn), std::sin(turn)}, v = plan::Left(u), rel = near - P2{z.x, z.z};
      const double keep = (z.width / 2 + kRing + .35) / step;
      if (keep > .5) continue;
      double lo[2], hi[2];
      for (int c = 0; c < 2; ++c) {
        const double size = r.Range(h.small, h.large) * (c ? .8 : 1), mid = plan::Dot(rel, c ? v : u);
        auto Set = [&](double q) { const double f = std::floor(q / step); return (f + std::min(1 - keep, std::max(keep, q / step - f))) * step; };
        lo[c] = Set(mid - size / 2);
        hi[c] = Set(mid + size / 2);
        if (hi[c] - lo[c] < 3.2) hi[c] = Set(lo[c] + step * .9);
      }
      Room o;
      o.w = hi[0] - lo[0];
      o.d = hi[1] - lo[1];
      if (o.w < 3 || o.d < 3 || o.w > h.large * 1.35 || o.d > h.large * 1.35) continue;
      o.at = P2{z.x, z.z} + u * ((lo[0] + hi[0]) / 2) + v * ((lo[1] + hi[1]) / 2);
      o.turn = turn;
      o.kind = z.kind;
      o.zone = k;
      o.height = h.height * r.Range(.96, 1.08);
      if (o.at.x < 14 || o.at.z < 14 || o.at.x > kSize - 14 || o.at.z > kSize - 14) continue;
      const Poly room = plan::Oblong(o.at, o.w + 2 * kRing, o.d + 2 * kRing, turn);
      if (!Free(plan::Oblong(o.at, o.w + 2 * kRing + 1.4, o.d + 2 * kRing + 1.4, turn))) continue;
      o.round = z.kind == Tank && !slant && std::abs(o.w - o.d) < 4 && r.Chance(.6);
      Lay(room, Mass, k, 0, true);
      o.shape = Lay(o.round ? plan::Oval(o.at, o.w, o.d, 20, turn) : plan::Oblong(o.at, o.w, o.d, turn), z.kind, k, o.height);
      if (!o.round && z.kind != Electric && std::min(o.w, o.d) > 8 && r.Chance(.5)) {
        // machines boxed in: a lane runs round them
        const double a = r.Range(1.5, 2.2), b = r.Range(1.5, 2.2);
        Lay(plan::Oblong(o.at, o.w - 2 * a, o.d - 2 * b, turn), Mass, k, 0, true);
        if (std::min(o.w - 2 * a, o.d - 2 * b) > 3.6) {
          Room in = o;
          in.w -= 2 * a + 2 * kRing;
          in.d -= 2 * b + 2 * kRing;
          in.shape = Lay(plan::Oblong(o.at, in.w, in.d, turn), z.kind, k, o.height);
          L.rooms.push_back(in);
          inner.push_back(static_cast<int>(L.rooms.size()) - 1);
        }
        ringed.push_back(o.shape);
      } else if (z.kind != Electric && std::min(o.w, o.d) > 5.5) {
        std::vector<P2> piers;
        for (int c = r.Int(4); c > 0; --c) {
          const double qv = r.Range(-.5, .5), qu = r.Range(-.5, .5); // one draw to a statement: compilers differ in the order within one
          const P2 q = o.at + u * (qu * (o.w - 3.6)) + v * (qv * (o.d - 3.6));
          bool ok = true;
          for (P2 e : piers) ok &= plan::Length(e - q) > 2.2;
          if (!ok) continue;
          piers.push_back(q);
          Lay(plan::Regular(q, r.Range(.25, .45), 4, turn), Mass, k, 0, true);
        }
      }
      kept.push_back(room);
      L.rooms.push_back(o);
    }
  }
  std::vector<int> inner, ringed;

  // ---------------------------------------------------------------- folded passages
  void Folds() {
    std::vector<plan::Fold> found;
    for (int t = 0; t < 12000 && found.size() < 28; ++t) {
      plan::Fold f;
      f.x = r.Range(14, kSize - 14);
      f.z = r.Range(14, kSize - 14);
      f.turn = L.zones[static_cast<size_t>(ZoneAt({f.x, f.z}))].turn + r.Int(8) * kPi / 4;
      bool ok = true;
      for (const plan::Fold& o : found) ok &= std::hypot(f.x - o.x, f.z - o.z) > 38;
      if (!ok) continue;
      const Poly foot = plan::Oblong({f.x, f.z}, 2 * plan::kFoldHalfU, 2 * plan::kFoldHalfV + .7, f.turn);
      if (!Free(plan::Oblong({f.x, f.z}, 2 * plan::kFoldHalfU + 9, 2 * plan::kFoldHalfV + 1.6, f.turn))) continue;
      // each mouth must come out into a tunnel within a few steps
      double reach[2] = {0, 0};
      for (int m = 0; m < 2; ++m) {
        const double s = m ? 1 : -1;
        for (double g = .5; g < 4.2 && reach[m] == 0; g += .25) {
          bool in = true;
          for (double c : {-.5, 0.0, .5}) in &= ra.At(plan::FromFold(f, {s * (plan::kFoldMouth + g), s * plan::kFoldPitch + c})) == 1 + Tunnel;
          if (in) reach[m] = g + .5;
        }
      }
      if (reach[0] == 0 || reach[1] == 0) continue;
      const int zone = ZoneAt({f.x, f.z});
      Lay(foot, Mass, zone, 0, true);
      for (Poly& p : plan::FoldShapes(f)) Lay(std::move(p), Folded, zone, kTunnelHeight);
      for (int m = 0; m < 2; ++m) {
        const double s = m ? 1 : -1;
        Lay(plan::Strip(plan::FromFold(f, {s * (plan::kFoldMouth - .02), s * plan::kFoldPitch}), plan::FromFold(f, {s * (plan::kFoldMouth + reach[m]), s * plan::kFoldPitch}), plan::kFoldWidth), Tunnel, zone, kTunnelHeight);
      }
      kept.push_back(plan::Oblong({f.x, f.z}, 2 * plan::kFoldHalfU + 5, 2 * plan::kFoldHalfV + .8, f.turn));
      found.push_back(f);
    }
    if (found.size() % 2) found.pop_back(); // it stays a dead end with a turn in it
    // each leads far away
    std::vector<int> left;
    for (size_t k = 0; k < found.size(); ++k) left.push_back(static_cast<int>(k));
    while (left.size() > 1) {
      const int a = left.front();
      left.erase(left.begin());
      size_t pick = 0;
      double most = -1;
      for (size_t k = 0; k < left.size(); ++k) {
        const plan::Fold& p = found[static_cast<size_t>(a)];
        const plan::Fold& q = found[static_cast<size_t>(left[k])];
        const double d = std::min(std::hypot(p.x - q.x, p.z - q.z), 280.0) + r.Range(0, 40);
        if (d > most) { most = d; pick = k; }
      }
      const int b = left[pick];
      left.erase(left.begin() + static_cast<std::ptrdiff_t>(pick));
      found[static_cast<size_t>(a)].to = b;
      found[static_cast<size_t>(b)].to = a;
    }
    L.map.folds = found;
    shut.assign(ra.open.size(), 0);
    for (const plan::Fold& f : found) ra.Over(plan::Oblong({f.x, f.z}, .8, plan::kFoldWidth + .5, f.turn), [&](int c) { shut[static_cast<size_t>(c)] = 1; });
  }

  // ---------------------------------------------------------------- doorways
  /** Is the floor open at a point? Asked of the shapes themselves: a cell of the raster may be off by its half. */
  bool OpenAt(P2 q) const {
    const int i = static_cast<int>(q.x / kBin), j = static_cast<int>(q.z / kBin);
    if (q.x < 0 || q.z < 0 || i >= kBins || j >= kBins) return false;
    const std::vector<int>& in = bins[static_cast<size_t>(j) * kBins + i];
    for (size_t k = in.size(); k-- > 0;) if (plan::Inside(L.map.shapes[static_cast<size_t>(in[k])].p, q)) return !L.map.shapes[static_cast<size_t>(in[k])].solid;
    return false;
  }
  /** Carry an end on along `n` until a body passes there into open floor. */
  P2 Through(P2 end, P2 n, double most = .6) const {
    const P2 s = plan::Left(n);
    for (double e = 0; e <= most; e += .05) {
      const P2 q = end + n * (e + .02);
      if (OpenAt(q) && OpenAt(q + s * .45) && OpenAt(q - s * .45)) return end + n * e;
    }
    return end;
  }
  struct Gap { P2 in, out, n; int zone; };
  std::vector<Gap> gaps;
  void Cut(Gap g, double w) {
    g.in = Through(g.in, g.n * -1);
    g.out = Through(g.out, g.n);
    Lay(plan::Strip(g.in, g.out, w), Doorway, g.zone, kDoorHigh);
    kept.push_back(plan::Strip(g.in - g.n * 1.1, g.out + g.n * .9, w + .5)); // nothing is put in the way of it
    gaps.push_back(g);
  }
  void Doors() {
    std::vector<Gap> can;
    const auto inside = [&](int k) { return std::find(inner.begin(), inner.end(), k) != inner.end(); };
    for (size_t k = 0; k < L.rooms.size(); ++k) {
      const Room& o = L.rooms[k];
      const P2 u{std::cos(o.turn), std::sin(o.turn)}, v = plan::Left(u);
      auto Try = [&](P2 face, P2 n) { // a point on its wall and the way out of it
        Gap g{face - n * .25, face + n * (kRing + .25), n, o.zone};
        const P2 s = plan::Left(n);
        for (double c : {-.65, 0.0, .65}) if (!ra.At(g.in - n * .35 + s * c) || !ra.At(g.out + n * .35 + s * c)) return;
        for (double c : {-.9, .9}) if (ra.At(face + n * (kRing / 2) + s * c)) return; // too close to another
        can.push_back(g);
      };
      if (o.round) {
        for (int t = 0; t < 20; ++t) { // the middle of each of its sides
          const double a = (t + 1) * kPi / 10, c = std::cos(a), s = std::sin(a);
          const P2 p = o.at + u * (o.w / 2 * c * std::cos(kPi / 20)) + v * (o.d / 2 * s * std::cos(kPi / 20)), n = plan::Unit(u * (o.d * c) + v * (o.w * s));
          // it stands in a square block: straight out to the tunnel behind it
          for (double g = .5; g < 3.4; g += .25)
            if (ra.At(p + n * g) == 1 + Tunnel) {
              Gap q{p - n * .25, p + n * (g + .2), n, o.zone};
              bool ok = true;
              for (double side : {-.5, .5}) ok &= ra.At(q.out + n * .3 + plan::Left(n) * side) != 0 && !ra.At(p + n * .3 + plan::Left(n) * (side * 1.7));
              if (ok) can.push_back(q);
              break;
            }
        }
        continue;
      }
      if (inside(static_cast<int>(k))) {
        for (int s : {-1, 1}) {
          Try(o.at + u * (s * o.w / 2) + v * r.Range(-.3, .3) * (o.d - 2), u * s);
          Try(o.at + v * (s * o.d / 2) + u * r.Range(-.3, .3) * (o.w - 2), v * s);
        }
        continue;
      }
      for (int side = 0; side < 4; ++side) {
        const P2 n = side == 0 ? u : side == 1 ? v : side == 2 ? u * -1 : v * -1, s = plan::Left(n);
        const double half = (side & 1 ? o.d : o.w) / 2, along = (side & 1 ? o.w : o.d) / 2 - .85;
        // wherever a tunnel has been cut off by this wall: in the middle of it
        double from = 0;
        bool in = false;
        for (double t = -along; t <= along + .2; t += .1) {
          const bool here = t <= along && ra.At(o.at + n * (half + kRing + .3) + s * t) != 0;
          if (here && !in) from = t;
          if (!here && in && t - from > 1.25) Try(o.at + n * half + s * ((from + t) / 2), n);
          in = here;
        }
      }
    }
    for (size_t k = can.size(); k > 1; --k) std::swap(can[k - 1], can[static_cast<size_t>(r.Int(static_cast<int>(k)))]);
    // first only the doorways that join what was apart, then a few more
    Relabel();
    std::vector<int> up(area.size());
    for (size_t k = 0; k < up.size(); ++k) up[k] = static_cast<int>(k);
    std::function<int(int)> Top = [&](int a) { while (up[static_cast<size_t>(a)] != a) a = up[static_cast<size_t>(a)] = up[static_cast<size_t>(up[static_cast<size_t>(a)])]; return a; };
    for (const Gap& g : can) {
      const int a = PartNear(g.in - g.n * .35), b = PartNear(g.out + g.n * .35);
      if (a < 0 || b < 0) continue;
      const bool joins = Top(a) != Top(b);
      if (!joins && !r.Chance(.14)) continue;
      up[static_cast<size_t>(Top(a))] = Top(b);
      Cut(g, r.Range(1.3, 1.55));
    }
  }
  /** A room that no tunnel touches gets a short one of its own, straight out of the wall. */
  void Reach() {
    for (int round = 0; round < 2; ++round) {
      Relabel();
      for (size_t k = 0; k < L.rooms.size(); ++k) {
        const Room& o = L.rooms[k];
        const P2 u{std::cos(o.turn), std::sin(o.turn)}, v = plan::Left(u);
        if (std::find(inner.begin(), inner.end(), static_cast<int>(k)) != inner.end()) continue;
        const bool ring = std::find(ringed.begin(), ringed.end(), o.shape) != ringed.end();
        const int own = PartNear(ring ? o.at + u * (o.w / 2 - .7) : o.at);
        if (own == main) continue;
        double least = 16;
        Gap best{};
        for (int side = 0; side < 4; ++side) {
          const P2 n = side == 0 ? u : side == 1 ? v : side == 2 ? u * -1 : v * -1, s = plan::Left(n);
          const double half = (side & 1 ? o.d : o.w) / 2, along = o.round ? 0 : (side & 1 ? o.w : o.d) / 2 - 1;
          for (double t = -along; t <= along; t += .5) {
            const P2 face = o.at + n * half + s * t;
            for (double g = kRing + .4; g < least; g += .25) {
              if (PartAt(face + n * g) != main) continue;
              const Gap q{face - n * .25, face + n * g, n, o.zone};
              const Poly p = plan::Strip(face + n * (kRing + .1), q.out, 1.6);
              if (ra.At(face - n * .5) && Free(p)) { least = g; best = q; }
              break;
            }
          }
        }
        if (least >= 16) continue;
        const P2 in = best.in, n = best.n;
        Lay(plan::Strip(in + n * (.25 + kRing), Through(best.out, n) + n * .1, 1.5), Tunnel, o.zone, kTunnelHeight);
        Cut({in, in + n * (.25 + kRing + .25), n, o.zone}, 1.4);
      }
    }
  }
  /** What is still cut off gets a tunnel of its own, the shortest there is. */
  void Rejoin() {
    for (int round = 0; round < 4; ++round) {
      Relabel();
      std::vector<uint8_t> no(ra.open.size(), 0);
      for (const Poly& p : kept) ra.Over(p, [&](int c) { no[static_cast<size_t>(c)] = 1; });
      struct Link { double far = 1e9; P2 a, b; };
      std::vector<Link> best(area.size());
      for (size_t c = 0; c < part.size(); ++c) {
        const int id = part[c], i = static_cast<int>(c) % ra.n, j = static_cast<int>(c) / ra.n;
        if (id < 0 || id == main || no[c] || i % 3 || j % 3 || area[static_cast<size_t>(id)] * kPx * kPx < 3) continue;
        const P2 a{(i + .5) * kPx, (j + .5) * kPx};
        Link& l = best[static_cast<size_t>(id)];
        for (int k = 0; k < 16; ++k) {
          const P2 e{std::cos(k * kPi / 8), std::sin(k * kPi / 8)};
          for (double g = kPx; g < std::min(l.far, 22.0); g += kPx) {
            const int o = ra.Cell(a + e * g);
            if (o < 0 || no[static_cast<size_t>(o)]) break;
            const int to = part[static_cast<size_t>(o)];
            if (to < 0 || to == id) continue;
            if (to == main && Free(plan::Strip(a, a + e * g, 1.6))) l = {g, a, a + e * g};
            break;
          }
        }
      }
      bool any = false;
      for (const Link& l : best) {
        if (l.far > 1e8) continue;
        const P2 e = plan::Unit(l.b - l.a);
        const int zone = ZoneAt((l.a + l.b) * .5);
        for (const Poly& p : {plan::Strip(l.a, l.b, 1.5), plan::Regular(l.a, .75, 8, std::atan2(e.z, e.x)), plan::Regular(l.b, .75, 8, std::atan2(e.z, e.x))}) Lay(p, Tunnel, zone, kTunnelHeight);
        any = true;
      }
      if (!any) break;
    }
    Relabel();
  }

  // ---------------------------------------------------------------- the way out
  /** Steps along whole tunnels from one node to all others. */
  std::vector<double> Walk(int from, std::vector<int>* by) const {
    std::vector<double> d(nodes.size(), 1e18);
    if (by) by->assign(nodes.size(), -1);
    std::priority_queue<std::pair<double, int>, std::vector<std::pair<double, int>>, std::greater<std::pair<double, int>>> q;
    d[static_cast<size_t>(from)] = 0;
    q.push({0, from});
    while (!q.empty()) {
      const auto [c, a] = q.top();
      q.pop();
      if (c > d[static_cast<size_t>(a)]) continue;
      for (int y : at[static_cast<size_t>(a)]) {
        const Way& w = L.ways[static_cast<size_t>(y)];
        if (!w.whole) continue;
        const int b = w.na == a ? w.nb : w.na;
        const double e = c + plan::Length(w.b - w.a);
        if (e < d[static_cast<size_t>(b)]) { d[static_cast<size_t>(b)] = e; if (by) (*by)[static_cast<size_t>(b)] = y; q.push({e, b}); }
      }
    }
    return d;
  }
  double View(P2 q, P2 dir) const { double t = 0; while (t < 60 && ra.At(q + dir * t)) t += kPx; return t; }

  int doorWay = -1, doorNode = -1;
  std::vector<int> doorBy;
  std::vector<double> doorWalk;
  bool StartAndDoor() {
    for (Way& y : L.ways) {
      const double l = plan::Length(y.b - y.a);
      y.whole = PartAt(y.a) == main;
      for (double t = 0; t <= l && y.whole; t += .3)
        for (double c : {-.3, 0.0, .3}) y.whole &= ra.At(y.a + plan::Unit(y.b - y.a) * t + plan::Left(plan::Unit(y.b - y.a)) * (c * y.w)) == 1 + Tunnel;
    }
    for (int tries = 0; tries < 400; ++tries) {
      const int s = r.Int(static_cast<int>(nodes.size()));
      const P2 q = nodes[static_cast<size_t>(s)];
      if (at[static_cast<size_t>(s)].empty() || PartAt(q) != main || q.x < 60 || q.z < 60 || q.x > kSize - 60 || q.z > kSize - 60) continue;
      const int k = L.zones[static_cast<size_t>(nodeZone[static_cast<size_t>(s)])].kind;
      if (k == Electric) continue; // not the narrowest first
      double best = 0;
      P2 look{1, 0};
      for (int y : at[static_cast<size_t>(s)]) {
        const Way& w = L.ways[static_cast<size_t>(y)];
        const P2 e = plan::Unit(w.na == s ? w.b - w.a : w.a - w.b);
        const double v = w.whole ? View(q, e) : 0;
        if (v > best) { best = v; look = e; }
      }
      if (best < 16 || best > 40) continue;
      const std::vector<double> d = Walk(s, nullptr);
      std::vector<int> can;
      for (size_t y = 0; y < L.ways.size(); ++y) { const Way& w = L.ways[y]; const double e = std::min(d[static_cast<size_t>(w.na)], d[static_cast<size_t>(w.nb)]); if (w.whole && plan::Length(w.b - w.a) > 5 && e > 24 && e < 75) can.push_back(static_cast<int>(y)); }
      for (int t = 0; t < 40 && !can.empty(); ++t) {
        const int y = can[static_cast<size_t>(r.Int(static_cast<int>(can.size())))];
        const Way& w = L.ways[static_cast<size_t>(y)];
        const P2 e = plan::Unit(w.b - w.a), n = plan::Left(e) * (r.Chance(.5) ? 1 : -1), m = (w.a + w.b) * .5;
        // solid ground behind it for the passage it closes
        const double face = w.w / 2;
        const Poly behind = plan::Strip(m + n * (face + .15), m + n * (face + 5), 1.9);
        if (!AllSolid(behind) || !Free(behind)) continue;
        std::vector<int> by;
        std::vector<double> walk = Walk(w.na, &by);
        // somewhere far off there must be a lamp to follow its wire to
        bool far = false;
        for (size_t o = 0; o < nodes.size(); ++o) far |= walk[o] > 150 && walk[o] < 270 && nodeZone[o] != w.zone && nodeZone[o] != nodeZone[static_cast<size_t>(s)];
        if (!far) continue;
        Lay(plan::Strip(m + n * (face - .3), m + n * (face + .34), 1.3), WayOut, w.zone, 2.25);
        Lay(plan::Strip(m + n * (face + .3), m + n * (face + 4.4), 1.0), WayOut, w.zone, 2.05);
        kept.push_back(plan::Strip(m, m + n * (face + 5), 2.2));
        const P2 sill = m + n * (face + .34);
        L.door = {sill.x, sill.z, std::atan2(n.z, n.x), 1.0, 2.05};
        L.start = {q.x, q.z, plan::YawOf(look)};
        doorWay = y;
        doorNode = w.na;
        doorBy = std::move(by);
        doorWalk = std::move(walk);
        return true;
      }
    }
    return false;
  }

  // ---------------------------------------------------------------- lamps
  std::vector<int> lampWay; // by lamp, -1 in rooms
  bool lost = false;        // no lamp could be hung before the door
  void AddLamp(P2 q, double y, double turn, double power, int shape, bool warm, uint32_t salt, bool steady) {
    plan::Lamp l;
    l.x = q.x;
    l.z = q.z;
    l.y = y;
    l.turn = turn;
    l.power = power;
    l.shape = shape;
    l.warm = warm;
    l.key = Hash(L.seed, salt, 171);
    const double t = r();
    l.style = steady || t < .72 ? -1 : t < .84 ? 3 : t < .92 ? 0 : t < .97 ? 1 : 2;
    L.map.lamps.push_back(l);
  }
  /** Room for a lamp and its hangers: open from end to end under one ceiling. */
  bool Hangs(P2 q, double turn) const {
    const double high = L.map.HeightAt(q);
    for (double t : {-.66, -.33, .33, .66}) if (std::abs(L.map.HeightAt(q + P2{std::cos(turn), std::sin(turn)} * t) - high) > .01) return false;
    return high > 0;
  }
  void Lamps() {
    std::vector<double> lit; // some districts have been looked after longer than others
    for (size_t k = 0; k < L.zones.size(); ++k) lit.push_back(r.Range(.58, .95));
    for (size_t y = 0; y < L.ways.size(); ++y) {
      const Way& w = L.ways[y];
      const P2 e = plan::Unit(w.b - w.a);
      const double l = plan::Length(w.b - w.a);
      const bool atDoor = static_cast<int>(y) == doorWay;
      const int many = !atDoor && l > 11 ? 2 : 1;
      for (int c = 0; c < many; ++c) {
        if (!atDoor && !r.Chance(lit[static_cast<size_t>(w.zone)] * (l > 6 ? 1.0 : .72))) continue;
        const P2 q = w.a + e * (l * (atDoor ? .5 : many == 2 ? .26 + .48 * c + r.Range(-.06, .06) : r.Range(.36, .64)));
        if (PartAt(q) != main || ra.At(q) != 1 + Tunnel || !ra.At(q + e * .8) || !ra.At(q - e * .8)) continue;
        const int s = L.map.TopAt(q);
        if (!Hangs(q, std::atan2(e.z, e.x)) || L.map.HeightAt(q) < kTunnelHeight - .01) { if (atDoor) lost = true; continue; }
        const Zone& z = L.zones[static_cast<size_t>(w.zone)];
        const bool changed = r.Chance(.06);
        const double power = atDoor ? .8 : r.Range(.7, 1.1);
        AddLamp(q, 2.20, std::atan2(e.z, e.x), power, s, z.warm != changed, static_cast<uint32_t>(y * 2) + static_cast<uint32_t>(c), atDoor);
        L.map.lamps.back().within = true;
        lampWay.push_back(static_cast<int>(y));
      }
    }
    for (size_t k = 0; k < L.rooms.size(); ++k) {
      const Room& o = L.rooms[k];
      const bool ring = std::find(ringed.begin(), ringed.end(), o.shape) != ringed.end();
      const P2 u{std::cos(o.turn), std::sin(o.turn)}, v = plan::Left(u);
      const bool longer = o.w >= o.d;
      const double y = o.height - .55;
      auto At = [&](P2 q, double turn, uint32_t salt) {
        const int s = L.map.TopAt(q);
        if (!Hangs(q, turn) || std::abs(L.map.HeightAt(q) - o.height) > .01 || PartAt(q) != main || L.map.Clear(q, 1.0) < .35) return;
        AddLamp(q, y, turn, r.Range(.9, 1.35), s, L.zones[static_cast<size_t>(o.zone)].warm, 100000 + static_cast<uint32_t>(k) * 8 + salt, false);
        lampWay.push_back(-1);
      };
      if (ring) { // two of the four lanes round the box
        const int side = r.Int(2) ? 1 : -1;
        At(o.at + v * (side * (o.d / 2 - .85)), o.turn, 0);
        At(o.at - u * (side * (o.w / 2 - .85)), o.turn + kPi / 2, 1);
        continue;
      }
      if (r.Chance(.1)) continue; // left dark long ago
      const double run = std::max(o.w, o.d), side = std::min(o.w, o.d), gone = r.Range(.05, .4);
      const int n = std::max(1, std::min(3, static_cast<int>(std::lround(run / 4.6)))), rows = side > 7.5 ? 2 : 1;
      int hung = 0;
      for (int c = 0; c < n * rows; ++c) {
        if (r.Chance(gone) && (hung > 0 || c + 1 < n * rows)) continue; // some have been taken down
        const double t = n == 1 ? r.Range(-.12, .12) * run : ((c % n + .5) / n - .5) * run, x = rows == 1 ? r.Range(-.1, .1) * side : (c / n - .5) * side * .5;
        const size_t before = L.map.lamps.size();
        At(o.at + (longer ? u : v) * t + (longer ? v : u) * x, longer ? o.turn : o.turn + kPi / 2, static_cast<uint32_t>(c));
        hung += L.map.lamps.size() > before;
      }
    }
    // circuits: some eight lamps around one another in the same district
    const std::vector<plan::Lamp>& lamps = L.map.lamps;
    std::vector<int> order(lamps.size());
    for (size_t k = 0; k < order.size(); ++k) order[k] = static_cast<int>(k);
    for (size_t k = order.size(); k > 1; --k) std::swap(order[k - 1], order[static_cast<size_t>(r.Int(static_cast<int>(k)))]);
    std::vector<int> circuit(lamps.size(), -1);
    int count = 0;
    for (int k : order) {
      if (circuit[static_cast<size_t>(k)] >= 0) continue;
      std::vector<std::pair<double, int>> by;
      for (size_t o = 0; o < lamps.size(); ++o) {
        const double d = std::hypot(lamps[o].x - lamps[static_cast<size_t>(k)].x, lamps[o].z - lamps[static_cast<size_t>(k)].z);
        if (circuit[o] < 0 && d < 26 && L.DistrictOf(static_cast<int>(o)) == L.DistrictOf(k)) by.push_back({d, static_cast<int>(o)});
      }
      std::sort(by.begin(), by.end());
      for (size_t c = 0; c < by.size() && c < 8; ++c) circuit[static_cast<size_t>(by[c].second)] = count;
      ++count;
    }
    for (size_t k = 0; k < lamps.size(); ++k) L.map.lamps[k].zone = circuit[k];
  }

  // ---------------------------------------------------------------- wires
  /** Under the ceiling along the tunnels, to one side of their middle. */
  std::vector<V3> Along(const std::vector<P2>& line, double side, double y) const {
    std::vector<V3> out;
    for (size_t k = 0; k < line.size(); ++k) {
      const bool first = k == 0, last = k + 1 == line.size();
      const P2 a = first ? P2{} : plan::Left(plan::Unit(line[k] - line[k - 1])), b = last ? P2{} : plan::Left(plan::Unit(line[k + 1] - line[k]));
      if (first || last) { const P2 q = line[k] + (first ? b : a) * side; out.push_back({q.x, y, q.z}); continue; }
      const double c = plan::Dot(a, b);
      if (c > -.1) { const P2 q = line[k] + (a + b) * (side / (1 + c)); out.push_back({q.x, y, q.z}); }
      else for (P2 n : {a, b}) { const P2 q = line[k] + n * side; out.push_back({q.x, y, q.z}); }
    }
    return out;
  }
  std::vector<P2> Trail(const std::vector<int>& by, int to) const {
    std::vector<P2> line{nodes[static_cast<size_t>(to)]};
    for (int n = to; by[static_cast<size_t>(n)] >= 0;) { const Way& w = L.ways[static_cast<size_t>(by[static_cast<size_t>(n)])]; n = w.na == n ? w.nb : w.na; line.push_back(nodes[static_cast<size_t>(n)]); }
    std::reverse(line.begin(), line.end());
    return line;
  }
  bool Wires() {
    // the lamp the lock hangs on
    std::vector<int> can;
    const int home = ZoneAt({L.start.x, L.start.z}), here = L.ways[static_cast<size_t>(doorWay)].zone;
    for (size_t k = 0; k < L.map.lamps.size(); ++k) {
      const int y = lampWay[k];
      if (y < 0 || !L.ways[static_cast<size_t>(y)].whole) continue;
      const Way& w = L.ways[static_cast<size_t>(y)];
      const double d = std::min(doorWalk[static_cast<size_t>(w.na)], doorWalk[static_cast<size_t>(w.nb)]);
      const int zone = L.DistrictOf(static_cast<int>(k));
      if (d > 140 && d < 280 && zone != home && zone != here && zone == w.zone) can.push_back(static_cast<int>(k));
    }
    if (can.empty()) return false;
    L.keyLamp = can[static_cast<size_t>(r.Int(static_cast<int>(can.size())))];
    L.map.lamps[static_cast<size_t>(L.keyLamp)].style = -1;
    std::vector<int> shapes;
    for (int k = 0; k < kBracketShapes; ++k) shapes.push_back(k);
    for (size_t k = shapes.size(); k > 1; --k) std::swap(shapes[k - 1], shapes[static_cast<size_t>(r.Int(static_cast<int>(k)))]);

    auto ToLamp = [&](std::vector<P2>& line, int lamp) { // from the last node on: the lamp hangs on a way there
      const Way& w = L.ways[static_cast<size_t>(lampWay[static_cast<size_t>(lamp)])];
      const plan::Lamp& l = L.map.lamps[static_cast<size_t>(lamp)];
      const P2 q{l.x, l.z};
      // not past the lamp and back again
      if (line.size() > 1) { const P2 a = line[line.size() - 2], b = line.back(); if ((plan::Length(a - w.a) < .01 && plan::Length(b - w.b) < .01) || (plan::Length(a - w.b) < .01 && plan::Length(b - w.a) < .01)) line.pop_back(); }
      line.push_back(q);
    };
    auto Hang = [&](std::vector<P2> line, double side, int bracket, int lamp) {
      Wire w;
      w.bracket = bracket;
      w.lamp = lamp;
      w.at = Along(line, side, 2.14 - .03 * (std::abs(side) > .4));
      const plan::Lamp& l = L.map.lamps[static_cast<size_t>(lamp)];
      w.at.push_back({l.x, 2.2, l.z});
      return w;
    };
    // the door's own
    {
      const Way& dw = L.ways[static_cast<size_t>(doorWay)];
      const Way& lw = L.ways[static_cast<size_t>(lampWay[static_cast<size_t>(L.keyLamp)])];
      const int to = doorWalk[static_cast<size_t>(lw.na)] < doorWalk[static_cast<size_t>(lw.nb)] ? lw.na : lw.nb;
      std::vector<P2> line = Trail(doorBy, to);
      const P2 m = (dw.a + dw.b) * .5;
      // it starts over the door, in the middle of its tunnel
      if (line.size() > 1 && plan::Length(line[1] - nodes[static_cast<size_t>(dw.nb)]) < .01) line.erase(line.begin());
      line.insert(line.begin(), m);
      ToLamp(line, L.keyLamp);
      const P2 n{std::cos(L.door.turn), std::sin(L.door.turn)};
      const double side = plan::Dot(plan::Left(plan::Unit(line[1] - line[0])), n) > 0 ? .36 : -.36;
      Wire w = Hang(line, side, shapes[0], L.keyLamp);
      // down to the frame over the door
      const P2 over = P2{L.door.x, L.door.z} - n * .37;
      w.at.insert(w.at.begin(), V3{over.x, 2.14, over.z});
      w.at.insert(w.at.begin(), V3{over.x, 2.0, over.z});
      for (size_t k = 1; k < w.at.size(); ++k) L.wireLength += std::hypot(w.at[k].x - w.at[k - 1].x, w.at[k].z - w.at[k - 1].z);
      L.wires.push_back(std::move(w));
    }
    // others cross its path, from lamp to lamp
    std::vector<int> route;
    {
      const Way& lw = L.ways[static_cast<size_t>(lampWay[static_cast<size_t>(L.keyLamp)])];
      for (int n = doorWalk[static_cast<size_t>(lw.na)] < doorWalk[static_cast<size_t>(lw.nb)] ? lw.na : lw.nb; doorBy[static_cast<size_t>(n)] >= 0;) { route.push_back(n); const Way& w = L.ways[static_cast<size_t>(doorBy[static_cast<size_t>(n)])]; n = w.na == n ? w.nb : w.na; }
      route.push_back(doorNode);
    }
    const double sides[] = {-.36, .47, -.47};
    for (int t = 0, made = 0; t < 60 && made < 14; ++t) {
      // through one node of the route, on to a lamp each way
      const int mid = made < 9 ? route[static_cast<size_t>(r.Int(static_cast<int>(route.size())))] : r.Int(static_cast<int>(nodes.size()));
      if (at[static_cast<size_t>(mid)].empty() || PartAt(nodes[static_cast<size_t>(mid)]) != main) continue;
      std::vector<int> by;
      const std::vector<double> d = Walk(mid, &by);
      std::vector<int> ends;
      for (size_t k = 0; k < L.map.lamps.size(); ++k) {
        if (lampWay[k] < 0 || !L.ways[static_cast<size_t>(lampWay[k])].whole || static_cast<int>(k) == L.keyLamp) continue;
        const Way& w = L.ways[static_cast<size_t>(lampWay[k])];
        const double e = std::min(d[static_cast<size_t>(w.na)], d[static_cast<size_t>(w.nb)]);
        if (e > 35 && e < 90) ends.push_back(static_cast<int>(k));
      }
      if (ends.size() < 2) continue;
      const int a = ends[static_cast<size_t>(r.Int(static_cast<int>(ends.size())))], b = ends[static_cast<size_t>(r.Int(static_cast<int>(ends.size())))];
      auto Near = [&](int lamp) { const Way& w = L.ways[static_cast<size_t>(lampWay[static_cast<size_t>(lamp)])]; return d[static_cast<size_t>(w.na)] < d[static_cast<size_t>(w.nb)] ? w.na : w.nb; };
      std::vector<P2> p = Trail(by, Near(a)), q = Trail(by, Near(b));
      if (a == b || p.size() < 3 || q.size() < 3 || plan::Length(p[1] - q[1]) < .1) continue; // no doubling back
      ToLamp(q, b);
      ToLamp(p, a);
      std::reverse(p.begin(), p.end());
      p.insert(p.end(), q.begin() + 1, q.end());
      Wire w = Hang(p, sides[made % 3], shapes[static_cast<size_t>(1 + made % (kBracketShapes - 1))], b);
      const plan::Lamp& l = L.map.lamps[static_cast<size_t>(a)];
      w.at.insert(w.at.begin(), V3{l.x, 2.2, l.z});
      L.wires.push_back(std::move(w));
      ++made;
    }
    return true;
  }

  // ---------------------------------------------------------------- machines and stores
  std::vector<uint8_t> atWall; // by prop
  bool Stand(Thing kind, P2 q, double turn, double w, double d, double h, int shape, double gap, bool wall = false) {
    plan::Prop p;
    p.kind = static_cast<int>(kind);
    p.x = q.x;
    p.z = q.z;
    p.turn = turn;
    p.w = w;
    p.d = d;
    p.h = h;
    p.look = Hash(L.seed, static_cast<uint32_t>(L.map.props.size()), 183);
    p.shape = shape;
    const Poly foot = p.Foot(), wide = p.Foot(gap), clear = p.Foot(.8);
    bool ok = true;
    ra.Over(foot, [&](int c) { ok &= ra.open[static_cast<size_t>(c)] == ra.open[static_cast<size_t>(std::max(0, ra.Cell(q)))] && ra.open[static_cast<size_t>(c)] != 0; });
    if (!ok) return false;
    for (const Poly& k : kept) if (plan::Meet(foot, k, .02) && std::abs(plan::Area(k)) < 12) return false; // doorways, not rooms
    for (size_t k = L.map.props.size(); k-- > firstProp;) if (plan::Meet(wall && !atWall[k] ? clear : wide, L.map.props[k].Foot(), .01)) return false;
    L.map.props.push_back(p);
    atWall.push_back(wall);
    return true;
  }
  size_t firstProp = 0;
  /** Whoever worked here had to put things somewhere. Some rooms were cleared: those stay as they are. */
  template <class Fn> void LeftBehind(const Room& o, Rng& q, Fn wall) {
    if (q.Chance(.18)) return;
    static const double share[][5] = {{0, 0, 0, 0, 0}, {.16, .05, .13, .12, .5}, {.07, .06, 0, .07, .4}, {.05, .16, 0, .05, .8}, {.12, .12, .05, .07, .6}, {.08, 0, .15, .10, .5}}; // by the kind of room
    const double* s = share[o.kind];
    wall(Thing::Workbench, 1.6, .62, .90, s[0]);
    wall(Thing::Locker, .80, .46, 1.86, s[1]);
    wall(Thing::Sacks, 1.05, .60, .52, s[2]);
    wall(Thing::Trolley, .58, .86, .98, s[3]);
    if (o.round) return;
    const P2 u{std::cos(o.turn), std::sin(o.turn)}, v = plan::Left(u);
    const auto Free = [&](Thing kind, double w, double d, double h, double gap, P2* where = nullptr, double* turn = nullptr) {
      for (int t = 0; t < 6; ++t) {
        const double a = q.Range(-.5, .5), b = q.Range(-.5, .5), lean = q.Range(-.25, .25);
        const int quarter = q.Int(4);
        const P2 p = o.at + u * (a * (o.w - 1.6)) + v * (b * (o.d - 1.6));
        if (!Stand(kind, p, o.turn + quarter * kPi / 2 + lean, w, d, h, o.shape, gap)) continue;
        if (where) { *where = p; *turn = o.turn + quarter * kPi / 2 + lean; }
        return true;
      }
      return false;
    };
    if (q.Chance(s[4])) { // somewhere to sit and wait
      P2 desk;
      double turn = 0;
      if (Free(Thing::Desk, 1.15, .62, .76, .75, &desk, &turn)) { const double skew = q.Range(-.5, .5), far = q.Range(.62, .8); Stand(Thing::Stool, desk + P2{std::sin(turn), -std::cos(turn)} * far, turn + skew, .36, .36, .46, o.shape, .02); }
    }
    for (int k = q.Int(3); k > 0; --k) Free(Thing::Spool, .92, .92, .56, .7);
    if (q.Chance(.35)) Free(Thing::Steps, .50, .95, 1.62, .7);
  }
  void Machines() {
    for (const Room& o : L.rooms) {
      if (PartAt(o.at) != main && std::find(ringed.begin(), ringed.end(), o.shape) == ringed.end()) continue;
      const bool ring = std::find(ringed.begin(), ringed.end(), o.shape) != ringed.end();
      const P2 u{std::cos(o.turn), std::sin(o.turn)}, v = plan::Left(u);
      firstProp = L.map.props.size();
      if (ring) continue; // a lane: keep it clear
      auto Wall = [&](Thing kind, double w, double d, double h, double share) { // its back to the walls, all the way round
        for (int side = 0; side < 4; ++side) {
          const P2 n = side == 0 ? u : side == 1 ? v : side == 2 ? u * -1 : v * -1, s = plan::Left(n);
          const double half = (side & 1 ? o.d : o.w) / 2 - d / 2 - .06, along = (side & 1 ? o.w : o.d) / 2 - w / 2 - .1;
          for (double t = -along + r.Range(0, .3); t <= along; t += w + .04) if (r.Chance(share)) Stand(kind, o.at + n * half + s * t, std::atan2(s.z, s.x) + kPi, w, d, h * r.Range(.96, 1.04), o.shape, 0, true);
        }
      };
      auto Rows = [&](Thing kind, double w, double d, double h, double gap, double share) { // free-standing, in rows
        const double iw = o.w - 2 * 1.15, id = o.d - 2 * 1.15;
        const int nu = static_cast<int>((iw + gap) / (w + gap)), nv = static_cast<int>((id + gap) / (d + gap));
        for (int j = 0; j < nv; ++j) for (int i = 0; i < nu; ++i) {
          if (!r.Chance(share)) continue;
          const P2 q = o.at + u * ((i - (nu - 1) / 2.0) * (nu > 1 ? std::min(w + gap + .8, (iw - w) / (nu - 1)) : 0)) + v * ((j - (nv - 1) / 2.0) * (nv > 1 ? std::min(d + gap + .8, (id - d) / (nv - 1)) : 0));
          Stand(kind, q, o.turn, w, d, h, o.shape, gap - .05);
        }
      };
      const bool lengthways = o.w > o.d;
      switch (o.kind) {
      case Boiler:
        if (lengthways) Rows(Thing::Boiler, std::min(4.4, o.w - 2.6), 1.9, 2.1, 1.1, .92); else Rows(Thing::Boiler, 1.9, std::min(4.4, o.d - 2.6), 2.1, 1.1, .92);
        Wall(Thing::Cabinet, .7, .35, 1.9, .10);
        Wall(Thing::Pump, 1.1, .6, .75, .22);
        break;
      case Tank:
        if (o.round || std::min(o.w, o.d) < 7) Stand(Thing::Tank, o.at, o.turn, std::min(3.6, std::min(o.w, o.d) - 2.4), std::min(3.6, std::min(o.w, o.d) - 2.4), 2.9, o.shape, .9);
        else Rows(Thing::Tank, 2.0, 2.0, r.Range(2.4, 3.0), 1.1, .85);
        if (!o.round) Wall(Thing::Pump, 1.1, .6, .75, .3);
        break;
      case Electric:
        Wall(Thing::Cabinet, .8, .45, 2.05, .8);
        break;
      case Store:
        Wall(Thing::Shelf, 1.8, .5, 2.0, .7);
        if (std::min(o.w, o.d) > 6) { if (lengthways) Rows(Thing::Shelf, 1.8, .5, 2.0, 1.15, .8); else Rows(Thing::Shelf, .5, 1.8, 2.0, 1.15, .8); }
        for (int c = r.Int(5); c > 0; --c) { const double w = r.Range(.45, .8), h = r.Range(.4, .8), a = r.Range(-.3, .3), qv = r.Range(-.5, .5), qu = r.Range(-.5, .5); Stand(Thing::Crate, o.at + u * (qu * (o.w - 1.4)) + v * (qv * (o.d - 1.4)), o.turn + a, w, w * .8, h, o.shape, .75); }
        break;
      default:
        for (int c = 1 + r.Int(6); c > 0; --c) { const double gap = r.Chance(.5) ? .02 : .8, a = r.Range(0, 6), qv = r.Range(-.5, .5), qu = r.Range(-.5, .5); Stand(Thing::Barrel, o.at + u * (qu * (o.w - 1.2)) + v * (qv * (o.d - 1.2)), a, .58, .58, .88, o.shape, gap); }
        Wall(Thing::Pump, 1.1, .6, .75, .2);
        break;
      }
      Rng q(Hash(L.seed, static_cast<uint32_t>(o.shape), 187));
      LeftBehind(o, q, Wall);
    }
    // odds and ends at the blind ends of the tunnels
    firstProp = L.map.props.size();
    for (size_t k = 0; k < nodes.size(); ++k) {
      if (at[k].size() != 1 || !r.Chance(.3) || PartAt(nodes[k]) != main || std::hypot(nodes[k].x - L.start.x, nodes[k].z - L.start.z) < 3) continue;
      const Way& w = L.ways[static_cast<size_t>(at[k][0])];
      if (!w.whole || w.w < 1.8) continue;
      const P2 e = plan::Unit(w.na == static_cast<int>(k) ? w.a - w.b : w.b - w.a), s = plan::Left(e);
      const int shape = L.map.TopAt(nodes[k]);
      const bool barrel = r.Chance(.5);
      const double side = (r.Chance(.5) ? 1 : -1) * (w.w / 2 - .5);
      if (barrel) Stand(Thing::Barrel, nodes[k] + e * (w.w / 2 - .5) + s * (side * .55), r.Range(0, 6), .58, .58, .88, shape, .1);
      else { const double h = r.Range(.4, .7), a = r.Range(-.12, .12); Stand(Thing::Crate, nodes[k] + e * (w.w / 2 - .45) + s * (side * .4), std::atan2(s.z, s.x) + a, .7, .5, h, shape, .1); }
    }
  }

  /** Nothing may close a way off: take out what does. */
  void ClearWays() {
    for (int round = 0; round < 6; ++round) {
      std::vector<uint8_t> no = shut;
      for (const plan::Prop& p : L.map.props) ra.Over(p.Foot(.12), [&](int c) { no[static_cast<size_t>(c)] = 2; });
      std::vector<uint8_t> way = ra.Passable(shut);
      // a cell next to a thing is no way through either
      for (size_t c = static_cast<size_t>(ra.n); c + ra.n < way.size(); ++c) for (int k : {0, -1, 1, -ra.n, ra.n}) if (no[c + static_cast<size_t>(static_cast<std::ptrdiff_t>(k))] == 2) way[c] = 0;
      std::vector<int> size;
      const std::vector<int> of = ra.Label(size, way);
      const int most = static_cast<int>(std::max_element(size.begin(), size.end()) - size.begin());
      std::vector<plan::Prop> keep;
      for (const plan::Prop& p : L.map.props) {
        bool closes = false;
        ra.Over(p.Foot(.6), [&](int c) { const int k = of[static_cast<size_t>(c)]; closes |= k >= 0 && k != most && part[static_cast<size_t>(c)] == main; });
        if (!closes) keep.push_back(p);
      }
      if (keep.size() == L.map.props.size()) return;
      L.map.props = std::move(keep);
    }
  }

  // ---------------------------------------------------------------- pipes
  void Run(V3 a, V3 b, double rad, Look look, bool bendA, bool bendB) {
    if (std::hypot(std::hypot(a.x - b.x, a.z - b.z), a.y - b.y) < .02) return;
    L.pipes.push_back({a, b, rad, look, bendA, bendB});
  }
  struct Line { double off, y, rad; Look look; };
  /** What runs overhead in one direction of one district: the same all along, so that it goes on from tunnel to tunnel. */
  std::vector<Line> Overhead(int zone, int dir) const {
    Rng q(Hash(L.seed, static_cast<uint32_t>(zone * 8 + dir), 191));
    const Zone& z = L.zones[static_cast<size_t>(zone)];
    static const Look kinds[][5] = {{Look::Grey, Look::Grey, Look::Grey, Look::Grey, Look::Grey}, {Look::Lagging, Look::Lagging, Look::Foil, Look::Red, Look::Rust}, {Look::Green, Look::Grey, Look::Lagging, Look::Rust, Look::Green}, {Look::Dark, Look::Grey, Look::Dark, Look::Foil, Look::Dark}, {Look::Grey, Look::Rust, Look::Grey, Look::Foil, Look::Dark}, {Look::Rust, Look::Rust, Look::Dark, Look::Grey, Look::Red}};
    const double half = z.width / 2 - .22, layer = 2.52 - .035 * dir;
    std::vector<Line> out;
    const int n = 3 + q.Int(4) + (z.kind == Boiler ? 1 : 0) - (z.kind == Electric ? 1 : 0);
    for (int k = 0; k < n * 4 && static_cast<int>(out.size()) < n; ++k) {
      const double t = q();
      Line l{0, 0, t < .35 ? q.Range(.018, .03) : t < .8 ? q.Range(.035, .055) : q.Range(.07, .095), kinds[z.kind][q.Int(5)]};
      if (l.look == Look::Lagging || l.look == Look::Foil) l.rad = std::max(l.rad, .05);
      l.off = q.Range(-half + l.rad, half - l.rad);
      l.y = layer - l.rad;
      bool ok = true;
      for (const Line& o : out) ok &= std::abs(o.off - l.off) > o.rad + l.rad + .02;
      if (ok) out.push_back(l);
    }
    return out;
  }
  void OverTunnels() {
    std::map<int, std::vector<Line>> seen;
    for (size_t y = 0; y < L.ways.size(); ++y) {
      const Way& w = L.ways[y];
      const double turn = L.zones[static_cast<size_t>(w.zone)].turn;
      P2 a = w.a, b = w.b;
      double an = std::atan2(b.z - a.z, b.x - a.x) - turn;
      int q = static_cast<int>(std::lround(an / (kPi / 4))) & 7;
      if (q >= 4) { std::swap(a, b); q -= 4; }
      const P2 e = plan::Unit(b - a), n = plan::Left(e);
      const double l = plan::Length(b - a);
      const bool seam = nodeZone[static_cast<size_t>(w.na)] != nodeZone[static_cast<size_t>(w.nb)];
      const int key = w.zone * 8 + (seam ? 4 : q);
      auto it = seen.find(key);
      if (it == seen.end()) it = seen.emplace(key, Overhead(w.zone, key & 7)).first;
      // does the same line go on past an end?
      auto Goes = [&](P2 end) {
        if (seam) return false;
        const int node = plan::Length(w.a - end) < .01 ? w.na : w.nb;
        for (int o : at[static_cast<size_t>(node)]) {
          if (o == static_cast<int>(y)) continue;
          const Way& x = L.ways[static_cast<size_t>(o)];
          if (x.zone == w.zone && nodeZone[static_cast<size_t>(x.na)] == nodeZone[static_cast<size_t>(x.nb)] && std::abs(plan::Cross(plan::Unit(x.b - x.a), e)) < .01) return true;
        }
        return false;
      };
      const bool ga = Goes(a), gb = Goes(b);
      for (const Line& i : it->second) {
        // piece by piece where the tunnel is still there
        const P2 off = n * i.off;
        double from = -1;
        for (double t = 0; t <= l + .25; t += .25) {
          const P2 at0 = a + e * std::min(t, l) + off;
          const bool in = t <= l + .01 && ra.At(at0) == 1 + Tunnel;
          if (in && from < 0) from = t;
          if ((!in || t + .25 > l + .25) && from >= 0) {
            const double mid = (from + std::min(t, l)) / 2;
            const P2 m = a + e * mid + off;
            const double more = w.w / 2 + .35;
            const double most0 = ga ? mid : mid + more, most1 = gb ? l - mid : l - mid + more;
            const double r0 = L.map.Ray(m, e * -1, most0), r1 = L.map.Ray(m, e, most1);
            const bool hang0 = !ga && r0 >= most0 - 1e-6, hang1 = !gb && r1 >= most1 - 1e-6;
            const P2 p = m - e * (r0 + (r0 < most0 - 1e-6 ? .04 : 0)), s = m + e * (r1 + (r1 < most1 - 1e-6 ? .04 : 0));
            if (r0 + r1 > .4) {
              Run({p.x, i.y, p.z}, {s.x, i.y, s.z}, i.rad, i.look, hang0, hang1);
              if (hang0) Run({p.x, i.y, p.z}, {p.x, kTunnelHeight + .02, p.z}, i.rad, i.look, false, false);
              if (hang1) Run({s.x, i.y, s.z}, {s.x, kTunnelHeight + .02, s.z}, i.rad, i.look, false, false);
              if (r0 + r1 > 2.5 && i.rad > .03) L.fittings.push_back({Fitting::Hanger, {m.x, i.y, m.z}, e, i.rad, i.rad});
            }
            from = -1;
          }
        }
      }
    }
  }
  /** Along the walls, round every corner, for a while each. */
  void OnWalls() {
    const std::vector<plan::Side>& sides = L.map.sides;
    auto Key = [](P2 q) { return std::pair<long, long>(std::lround(q.x * 500), std::lround(q.z * 500)); };
    std::map<std::pair<long, long>, int> starts, ends;
    auto Fits = [&](const plan::Side& s) { return s.y0 <= 0 && L.map.shapes[static_cast<size_t>(s.shape)].kind == Tunnel; };
    for (size_t k = 0; k < sides.size(); ++k) if (Fits(sides[k])) { starts[Key(sides[k].a)] = static_cast<int>(k); ends[Key(sides[k].b)] = static_cast<int>(k); }
    std::vector<uint8_t> used(sides.size(), 0);
    struct Slot { double y, rad, off; };
    static const Slot slots[] = {{.24, .095, .125}, {.50, .045, .07}, {.66, .055, .08}, {.86, .030, .05}, {1.06, .040, .065}, {1.24, .024, .045}, {1.78, .050, .075}, {1.94, .028, .05}};
    for (int pass = 0; pass < 2; ++pass)
      for (size_t k = 0; k < sides.size(); ++k) {
        if (used[k] || !Fits(sides[k]) || (pass == 0 && ends.count(Key(sides[k].a)))) continue; // first the chains that have a beginning
        std::vector<int> chain;
        for (int c = static_cast<int>(k); c >= 0 && !used[static_cast<size_t>(c)];) {
          used[static_cast<size_t>(c)] = 1;
          chain.push_back(c);
          const auto it = starts.find(Key(sides[static_cast<size_t>(c)].b));
          c = it == starts.end() ? -1 : it->second;
        }
        std::vector<double> s{0};
        for (int c : chain) s.push_back(s.back() + plan::Length(sides[static_cast<size_t>(c)].b - sides[static_cast<size_t>(c)].a));
        const double all = s.back();
        if (all < 1.2) continue;
        for (const Slot& t : slots) {
          double p = r.Range(0, 14);
          while (p < all - 1) {
            const int zone = L.map.shapes[static_cast<size_t>(sides[static_cast<size_t>(chain[static_cast<size_t>(std::upper_bound(s.begin(), s.end() - 1, p) - s.begin() - 1)])].shape)].zone;
            const int kind = L.zones[static_cast<size_t>(zone)].kind;
            const double share = kind == Boiler ? .55 : kind == Tank ? .5 : kind == Electric ? .32 : kind == Store ? .28 : .4;
            const double len = r.Range(5, 34);
            if (r.Chance(share) && !(kind == Electric && t.rad > .05)) {
              static const Look looks[][4] = {{Look::Grey, Look::Grey, Look::Grey, Look::Grey}, {Look::Lagging, Look::Foil, Look::Red, Look::Lagging}, {Look::Green, Look::Grey, Look::Rust, Look::Lagging}, {Look::Dark, Look::Dark, Look::Grey, Look::Foil}, {Look::Grey, Look::Rust, Look::Dark, Look::Grey}, {Look::Rust, Look::Red, Look::Dark, Look::Rust}};
              WallRun(chain, s, std::max(.15, p), std::min(all - .15, p + len), t.y, t.rad, t.off, looks[kind][r.Int(4)]);
            }
            p += len + r.Range(.5, 6);
          }
        }
      }
  }
  void WallRun(const std::vector<int>& chain, const std::vector<double>& s, double from, double to, double y, double rad, double off, Look look) {
    const std::vector<plan::Side>& sides = L.map.sides;
    bool open = false;
    P2 last{};
    for (size_t k = 0; k < chain.size(); ++k) {
      if (s[k + 1] <= from) continue;
      if (s[k] >= to) break;
      const plan::Side& w = sides[static_cast<size_t>(chain[k])];
      const P2 e = plan::Unit(w.b - w.a);
      auto Corner = [&](size_t i, bool& sharp) { // between side i and the next, `off` from both
        const plan::Side& p = sides[static_cast<size_t>(chain[i])];
        const plan::Side& q = sides[static_cast<size_t>(chain[i + 1])];
        const double c = plan::Dot(p.n, q.n);
        sharp = c < -.35;
        return p.b + (p.n + q.n) * (off / std::max(.4, 1 + c));
      };
      bool sharp = false, in = false;
      P2 a = w.a + e * std::max(0.0, from - s[k]) + w.n * off;
      if (!open) in = true; else a = last;
      P2 b = w.a + e * (std::min(to, s[k + 1]) - s[k]) + w.n * off;
      bool ends = to <= s[k + 1] || k + 1 == chain.size();
      if (!ends) { const P2 c = Corner(k, sharp); if (sharp) { ends = true; b = w.b - e * .12 + w.n * off; } else b = c; }
      if (in && plan::Dot(b - a, e) < .05) { // nothing of it on this side: begin on the next
        if (ends) return;
        from = s[k + 1] + .12;
        continue;
      }
      if (in) Run({a.x - w.n.x * (off + .03), y, a.z - w.n.z * (off + .03)}, {a.x, y, a.z}, rad, look, false, false); // out of the wall
      if (plan::Dot(b - a, e) > .01) {
        Run({a.x, y, a.z}, {b.x, y, b.z}, rad, look, in, true);
        const double l = plan::Length(b - a);
        if (l > 1.5 && rad > .025) {
          const double t = r.Range(.3, .7);
          const P2 m = a + (b - a) * t;
          if (rad > .04 && r.Chance(.16)) L.fittings.push_back({r.Chance(.7) ? Fitting::Wheel : Fitting::Gauge, {m.x + w.n.x * rad, y, m.z + w.n.z * rad}, w.n, rad * 1.9 + .03, rad});
        }
      }
      if (ends) { Run({b.x, y, b.z}, {b.x - w.n.x * (off + .03), y, b.z - w.n.z * (off + .03)}, rad, look, false, false); return; }
      open = true;
      last = b;
    }
  }
  void OverRooms() {
    static const Look looks[][4] = {{Look::Grey, Look::Grey, Look::Grey, Look::Grey}, {Look::Lagging, Look::Foil, Look::Lagging, Look::Red}, {Look::Green, Look::Grey, Look::Green, Look::Lagging}, {Look::Dark, Look::Foil, Look::Dark, Look::Grey}, {Look::Grey, Look::Rust, Look::Foil, Look::Grey}, {Look::Rust, Look::Dark, Look::Rust, Look::Red}};
    for (const Room& o : L.rooms) {
      const P2 u{std::cos(o.turn), std::sin(o.turn)}, v = plan::Left(u);
      const bool ring = std::find(ringed.begin(), ringed.end(), o.shape) != ringed.end();
      for (int c = 0; c < 2; ++c) {
        const P2 e = c ? v : u, n = plan::Left(e);
        const double across = (c ? o.w : o.d) / 2 - .25, top = o.height - .06 - .2 * c;
        for (double t = -across + r.Range(0, .8); t < across; t += r.Range(.35, 2.2)) {
          const double rad = r.Range(.03, .10);
          const P2 m = o.at + n * t + (ring ? e * (((c ? o.d : o.w) / 2 - .8) * (r.Chance(.5) ? 1 : -1)) : P2{});
          if (ra.At(m) != 1 + o.kind) continue;
          const double r0 = L.map.Ray(m, e * -1, 40), r1 = L.map.Ray(m, e, 40);
          const P2 a = m - e * (r0 + .04), b = m + e * (r1 + .04);
          Run({a.x, top - rad, a.z}, {b.x, top - rad, b.z}, rad, looks[o.kind][r.Int(4)], false, false);
        }
      }
    }
    // down to what stands below
    for (const plan::Prop& p : L.map.props) {
      const double top = L.map.shapes[static_cast<size_t>(p.shape)].height;
      const P2 u{std::cos(p.turn), std::sin(p.turn)}, v = plan::Left(u);
      Rng q(p.look);
      auto Down = [&](double du, double dv, double y, double rad, Look look) { const P2 at0 = P2{p.x, p.z} + u * du + v * dv; Run({at0.x, y, at0.z}, {at0.x, top + .02, at0.z}, rad, look, false, false); };
      switch (static_cast<Thing>(p.kind)) {
      case Thing::Boiler: { const bool lie = p.w > p.d; const double s = (lie ? p.w : p.d) * .28; for (int c : {-1, 1}) if (q.Chance(.85)) Down(lie ? c * s : 0, lie ? 0 : c * s, p.h - .12, q.Range(.06, .12), q.Chance(.6) ? Look::Lagging : Look::Red); break; }
      case Thing::Tank: Down(p.w * .2, 0, p.h - .1, .07, Look::Green); if (q.Chance(.6)) Down(-p.w * .22, p.d * .1, p.h - .12, .045, Look::Grey); break;
      case Thing::Pump: Down(-p.w * .3, 0, .5, .05, q.Chance(.5) ? Look::Grey : Look::Red); break;
      case Thing::Cabinet: if (q.Chance(.7)) { Down(-.12, 0, p.h - .02, .022, Look::Dark); Down(.02, 0, p.h - .02, .022, Look::Dark); Down(.1, .03, p.h - .02, .014, Look::Dark); } break;
      default: break;
      }
    }
  }
  /** Inside a folded passage: the same in every one, down to the last pipe. */
  void InFolds() {
    std::vector<Pipe> one;
    std::vector<Fitting> fit;
    {
      const size_t from = L.pipes.size();
      const double wall = plan::kFoldWidth / 2, h = plan::kFoldTurn + wall, p = plan::kFoldPitch, m = plan::kFoldMouth;
      auto V = [](double u, double y, double v) { return V3{u, y, v}; };
      for (const Line& i : {Line{-.42, 2.44, .08, Look::Lagging}, Line{-.2, 2.47, .05, Look::Rust}, Line{.12, 2.48, .035, Look::Grey}, Line{.4, 2.43, .06, Look::Green}}) {
        Run(V(-m, i.y, -p + i.off), V(plan::kFoldTurn + i.off, i.y, -p + i.off), i.rad, i.look, false, true);
        Run(V(plan::kFoldTurn + i.off, i.y, -p + i.off), V(plan::kFoldTurn + i.off, i.y, i.off * -1), i.rad, i.look, true, true);
        Run(V(plan::kFoldTurn + i.off, i.y, i.off * -1), V(-plan::kFoldTurn + i.off, i.y, i.off * -1), i.rad, i.look, true, true);
        Run(V(-plan::kFoldTurn + i.off, i.y, i.off * -1), V(-plan::kFoldTurn + i.off, i.y, p + i.off), i.rad, i.look, true, true);
        Run(V(-plan::kFoldTurn + i.off, i.y, p + i.off), V(m, i.y, p + i.off), i.rad, i.look, true, false);
      }
      for (const Line& i : {Line{.13, .26, .095, Look::Foil}, Line{.07, .56, .04, Look::Red}, Line{.065, 1.1, .035, Look::Grey}}) {
        const double o = i.off;
        // the outer wall of both turns
        Run(V(-m, i.y, -p - wall + o), V(h - o, i.y, -p - wall + o), i.rad, i.look, false, true);
        Run(V(h - o, i.y, -p - wall + o), V(h - o, i.y, wall - o), i.rad, i.look, true, true);
        Run(V(h - o, i.y, wall - o), V(-plan::kFoldTurn + wall + .3, i.y, wall - o), i.rad, i.look, true, true);
        Run(V(-plan::kFoldTurn + wall + .3, i.y, wall - o), V(-plan::kFoldTurn + wall + .3, i.y, wall + .03), i.rad, i.look, false, false);
      }
      one.assign(L.pipes.begin() + static_cast<std::ptrdiff_t>(from), L.pipes.end());
      L.pipes.resize(from);
      fit.push_back({Fitting::Wheel, V(.7, .56, wall - .11), {0, -1}, .10, .04});
      fit.push_back({Fitting::Gauge, V(-1.0, 1.1, wall - .10), {0, -1}, .08, .035});
    }
    for (const plan::Fold& f : L.map.folds) {
      auto To = [&](V3 q) { const P2 w = plan::FromFold(f, {q.x, q.z}); return V3{w.x, q.y, w.z}; };
      for (Pipe p : one) { p.a = To(p.a); p.b = To(p.b); L.pipes.push_back(p); }
      for (Fitting t : fit) { t.at = To(t.at); t.n = plan::FromFold(f, t.n) - P2{f.x, f.z}; L.fittings.push_back(t); }
      const std::pair<P2, double> lamps[] = {{{-1.2, -plan::kFoldPitch}, 0}, {{0, 0}, 0}, {{1.2, plan::kFoldPitch}, 0}};
      for (int k = 0; k < 3; ++k) {
        const P2 q = plan::FromFold(f, lamps[k].first);
        AddLamp(q, 2.20, f.turn, .8, L.map.TopAt(q), true, 0, true);
        plan::Lamp& l = L.map.lamps.back();
        l.key = 977 + static_cast<uint32_t>(k); // they keep time together
        l.style = k == 1 ? -1 : 0;
        l.zone = -1;
        lampWay.push_back(-1);
      }
    }
  }
  /** No pipe ends in the air: each goes on to the next wall, or up into the slab, or is closed with a plate. */
  void Finish() {
    using Cell = std::pair<long, long>;
    const auto At = [](V3 q) { return Cell{std::lround(q.x), std::lround(q.z)}; };
    std::map<Cell, std::vector<V3>> ends;
    for (const Pipe& p : L.pipes) for (V3 q : {p.a, p.b}) ends[At(q)].push_back(q);
    const size_t n = L.pipes.size();
    for (size_t k = 0; k < n; ++k)
      for (int e = 0; e < 2; ++e) {
        const Pipe p = L.pipes[k];
        if (e ? p.bendB : p.bendA) continue;
        const V3 q = e ? p.b : p.a, o = e ? p.a : p.b;
        const double l = std::hypot(std::hypot(q.x - o.x, q.z - o.z), q.y - o.y);
        const V3 d{(q.x - o.x) / l, (q.y - o.y) / l, (q.z - o.z) / l};
        const P2 at0{q.x, q.z}, on{q.x + d.x * .07, q.z + d.z * .07};
        const double high = L.map.HeightAt(on), y = q.y + d.y * .07;
        if (high <= 0 || y > high - .02 || y < 0) continue; // into a wall, the slab or the floor
        int met = 0;
        for (long i = -1; i <= 1; ++i) for (long j = -1; j <= 1; ++j) { const auto it = ends.find({At(q).first + i, At(q).second + j}); if (it != ends.end()) for (V3 v : it->second) met += std::abs(v.x - q.x) + std::abs(v.y - q.y) + std::abs(v.z - q.z) < .09; }
        if (met > 1) continue;
        bool into = false;
        for (const plan::Prop& s : L.map.props) into |= std::abs(s.x - q.x) < 5 && std::abs(s.z - q.z) < 5 && q.y < s.h + .1 && plan::Inside(s.Foot(.06), at0);
        if (into) continue;
        const auto Set = [&](V3 to, bool bend) { Pipe& i = L.pipes[k]; (e ? i.b : i.a) = to; (e ? i.bendB : i.bendA) = bend; };
        const bool folded = L.map.shapes[static_cast<size_t>(L.map.FloorAt(on))].kind == Folded;
        if (std::abs(d.y) > .5) { if (d.y > 0) Set({q.x, high + .02, q.z}, false); else Set({q.x, -.02, q.z}, false); continue; }
        const P2 dir = plan::Unit(P2{d.x, d.z});
        const double far = L.map.Ray(at0, dir, 9);
        const P2 end = at0 + dir * (far + .04), half = at0 + dir * (far / 2);
        const int mid = L.map.FloorAt(half);
        if (!folded && far < 8.9 && (q.y > 2.2 || far < .6) && mid >= 0 && L.map.shapes[static_cast<size_t>(mid)].kind != Folded) { Set({end.x, q.y, end.z}, false); continue; }
        // beside a wall: round into it
        bool done = false;
        for (double s : {-1.0, 1.0}) {
          const P2 side = plan::Left(dir) * s, back = at0 - dir * .02;
          const double gap = L.map.Ray(back, side, .3);
          if (done || gap > .22) continue;
          const P2 in = at0 + side * (gap + .04);
          Set(q, true);
          Run(q, {in.x, q.y, in.z}, p.r, p.look, false, false);
          done = true;
        }
        if (done) continue;
        if (q.y > 2.2 && !folded) { const double top = L.map.HeightAt(at0); Set(q, true); Run(q, {q.x, (top > 0 ? top : high) + .02, q.z}, p.r, p.look, false, false); continue; }
        L.fittings.push_back({Fitting::Cap, q, dir, p.r, p.r});
      }
  }
  /** Which length goes on round each corner. */
  void Join() {
    struct End { double key; int k, e; };
    const auto Of = [&](int k, int e) { const Pipe& p = L.pipes[static_cast<size_t>(k)]; return e ? p.b : p.a; };
    const auto Key = [](V3 q) { return q.x + .6180339887 * q.y + 1.4142135624 * q.z; }; // two that are one have nearly the same, and hardly any others do
    std::vector<End> ends;
    ends.reserve(L.pipes.size() * 2);
    for (int k = 0; k < static_cast<int>(L.pipes.size()); ++k) for (int e = 0; e < 2; ++e) ends.push_back({Key(Of(k, e)), k, e});
    std::sort(ends.begin(), ends.end(), [](const End& a, const End& b) { return a.key != b.key ? a.key < b.key : a.k != b.k ? a.k < b.k : a.e < b.e; });
    for (int k = 0; k < static_cast<int>(L.pipes.size()); ++k)
      for (int e = 0; e < 2; ++e) {
        Pipe& p = L.pipes[static_cast<size_t>(k)];
        int& on = e ? p.onB : p.onA;
        if (!(e ? p.bendB : p.bendA) || on >= 0) continue;
        const V3 q = Of(k, e);
        const double key = Key(q);
        for (auto it = std::lower_bound(ends.begin(), ends.end(), key - 2e-4, [](const End& a, double v) { return a.key < v; }); it != ends.end() && it->key < key + 2e-4 && on < 0; ++it) {
          if (it->k == k) continue;
          Pipe& s = L.pipes[static_cast<size_t>(it->k)];
          const V3 v = Of(it->k, it->e);
          int& back = it->e ? s.onB : s.onA;
          if (back >= 0 || s.r != p.r || std::abs(v.x - q.x) + std::abs(v.y - q.y) + std::abs(v.z - q.z) > 1e-4) continue;
          on = it->k;
          back = k;
        }
      }
  }
  void Sort() {
    L.dressing.assign(L.map.chunks.size(), {});
    auto Of = [&](double x, double z) {
      const int s = L.map.FloorAt({x, z});
      if (s >= 0) return L.map.ChunkOf(s);
      const int i = std::min(L.map.cols - 1, std::max(0, static_cast<int>(x / plan::kChunk))), j = std::min(L.map.rows - 1, std::max(0, static_cast<int>(z / plan::kChunk)));
      return j * L.map.cols + i;
    };
    for (size_t k = 0; k < L.pipes.size(); ++k) L.dressing[static_cast<size_t>(Of((L.pipes[k].a.x + L.pipes[k].b.x) / 2, (L.pipes[k].a.z + L.pipes[k].b.z) / 2))].pipes.push_back(static_cast<int>(k));
    for (size_t k = 0; k < L.fittings.size(); ++k) { const Fitting& f = L.fittings[k]; L.dressing[static_cast<size_t>(Of(f.at.x + f.n.x * .1, f.at.z + f.n.z * .1))].fittings.push_back(static_cast<int>(k)); }
    for (size_t k = 0; k < L.wires.size(); ++k)
      for (size_t c = 0; c + 1 < L.wires[k].at.size(); ++c) { const V3 a = L.wires[k].at[c], b = L.wires[k].at[c + 1]; L.dressing[static_cast<size_t>(Of((a.x + b.x) / 2, (a.z + b.z) / 2))].wires.push_back({static_cast<int>(k), static_cast<int>(c)}); }
  }
};

} // namespace

bool Build(Level& level, uint32_t seed) {
  level = Level{};
  level.seed = seed;
  level.map.w = level.map.d = kSize;
  Builder b(level, Hash(seed, 2, 160));
  b.Districts();
  b.Tunnels();
  b.Rooms();
  b.Folds();
  b.Doors();
  b.Reach();
  b.Rejoin();
  if (!b.StartAndDoor()) return false;
  level.map.Finish();
  if (std::vector<kit::Slit> slits = kit::Slits(level.map, nullptr); !slits.empty()) {
    for (kit::Slit& s : slits) { plan::Shape o; o.p = std::move(s.piece); o.zone = s.zone; o.kind = Mass; o.height = 0; o.solid = true; level.map.Add(std::move(o)); }
    level.map.Finish();
  }
  b.Lamps();
  if (b.lost) return false;
  if (!b.Wires()) return false;
  b.Machines();
  b.ClearWays();
  b.OverTunnels();
  b.OnWalls();
  b.OverRooms();
  b.InFolds();
  b.Finish();
  b.Join();
  level.map.Group();
  b.Sort();
  return true;
}

uint32_t Print(const Level& level) {
  uint32_t h = Hash(level.seed, static_cast<uint32_t>(level.map.lamps.size()), static_cast<uint32_t>(level.keyLamp));
  for (const plan::Lamp& l : level.map.lamps) h = Hash(h, static_cast<uint32_t>(std::lround(l.x * 20)), static_cast<uint32_t>(std::lround(l.z * 20)));
  return h;
}

bool Fuses::Has(int lamp) const { return std::binary_search(out.begin(), out.end(), lamp); }
void Fuses::Turn(int lamp) {
  const auto it = std::lower_bound(out.begin(), out.end(), lamp);
  if (it != out.end() && *it == lamp) out.erase(it); else out.insert(it, lamp);
}

bool Live(const Level& level, const Fuses& fuses, int lamp) {
  const int circuit = level.map.lamps[static_cast<size_t>(lamp)].zone;
  if (circuit < 0) return true; // the folded passages have their own
  for (int k : fuses.out) if (level.map.lamps[static_cast<size_t>(k)].zone == circuit || (k == level.keyLamp && level.DistrictOf(k) == level.DistrictOf(lamp))) return false;
  return true;
}

bool PastDoor(const Level& level, double x, double z) {
  const P2 in{std::cos(level.door.turn), std::sin(level.door.turn)}, d = P2{x, z} - P2{level.door.x, level.door.z};
  const double along = Dot(d, in), aside = std::abs(d.x * -in.z + d.z * in.x);
  return along > 1.6 && along < 4.6 && aside < level.door.w;
}

int LampAimedAt(const Level& level, V3 eye, V3 look) {
  int best = -1;
  double least = .16; // how far off the middle of the lamp the aim may be, by distance
  for (size_t k = 0; k < level.map.lamps.size(); ++k) {
    const plan::Lamp& l = level.map.lamps[k];
    if (!l.within || std::abs(l.x - eye.x) > 2 || std::abs(l.z - eye.z) > 2) continue;
    const P2 along = P2{std::cos(l.turn), std::sin(l.turn)};
    for (double t = -.5; t <= .51; t += .25) {
      const V3 d{l.x + along.x * t - eye.x, l.y - eye.y, l.z + along.z * t - eye.z};
      const double far = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z), ahead = d.x * look.x + d.y * look.y + d.z * look.z;
      if (far > 1.7 || ahead <= 0) continue;
      const double miss = std::sqrt(std::max(0.0, far * far - ahead * ahead));
      if (miss < least && level.map.Sees({eye.x, eye.z}, {l.x, l.z})) { least = miss; best = static_cast<int>(k); }
    }
  }
  return best;
}

} // namespace pipes
} // namespace yr
