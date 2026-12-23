#include "YRDriftKit.h"

#include <algorithm>
#include <array>
#include <map>

namespace yr {
namespace drift {

namespace {
constexpr double kEps = 1e-4;
constexpr double kMostFacet = 12.0; // a side
/** The two axes across a direction, in order. */
void Across(int axis, int& u, int& v) { u = axis == 0 ? 1 : 0; v = axis == 2 ? 1 : 2; }

bool Cut(const Rect2& r, const Rect2& c, std::vector<Rect2>& rest) {
  const double u0 = std::max(r.u0, c.u0), v0 = std::max(r.v0, c.v0), u1 = std::min(r.u1, c.u1), v1 = std::min(r.v1, c.v1);
  if (u1 - u0 < kEps || v1 - v0 < kEps) { rest.push_back(r); return false; }
  if (v0 - r.v0 > kEps) rest.push_back({r.u0, r.v0, r.u1, v0});
  if (r.v1 - v1 > kEps) rest.push_back({r.u0, v1, r.u1, r.v1});
  if (u0 - r.u0 > kEps) rest.push_back({r.u0, v0, u0, v1});
  if (r.u1 - u1 > kEps) rest.push_back({u1, v0, r.u1, v1});
  return true;
}
} // namespace

int NearestDir(V3 v) {
  const double x = std::fabs(v.x), y = std::fabs(v.y), z = std::fabs(v.z);
  const int a = x >= y && x >= z ? 0 : y >= z ? 1 : 2;
  return a * 2 + (v[a] < 0 ? 1 : 0);
}
int CrossDir(int a, int b) { return NearestDir(Cross(DirOf(a), DirOf(b))); }
Box3 Grown(const Box3& b, double m) { return {{b.lo.x - m, b.lo.y - m, b.lo.z - m}, {b.hi.x + m, b.hi.y + m, b.hi.z + m}}; }
bool Meet(const Box3& a, const Box3& b, double m) {
  return a.lo.x < b.hi.x + m && a.hi.x > b.lo.x - m && a.lo.y < b.hi.y + m && a.hi.y > b.lo.y - m && a.lo.z < b.hi.z + m && a.hi.z > b.lo.z - m;
}
Box3 Round(V3 a, V3 b) {
  return {{std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}, {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}};
}
Frame StandingOn(V3 o, int up, int turn) {
  Frame f;
  f.o = o; f.y = up;
  f.x = AxisOf(up) == 0 ? 4 : 0;
  f.z = CrossDir(f.x, up);
  for (int k = 0; k < (turn & 3); ++k) f = f.Turned();
  return f;
}
V3 Albedo(Look look) {
  switch (look) {
    case Look::Blue: return {.075, .14, .31};
    case Look::Navy: return {.10, .175, .35};
    case Look::Carpet: return {.40, .29, .14};
    case Look::Paper: return {.78, .655, .345};
    case Look::Tiles: return {.72, .69, .58};
    case Look::White: return {.70, .67, .58};
    case Look::Wood: return {.25, .165, .10};
    case Look::Concrete: return {.33, .33, .31};
    case Look::Screed: return {.20, .20, .19};
    case Look::Steel: return {.34, .35, .35};
    case Look::Seat: return {.62, .24, .06};
    case Look::Dark: return {.03, .03, .032};
    case Look::Sheet: return {.78, .75, .66};
    case Look::Lamp: return {.8, .8, .75};
    case Look::LampOff: return {.55, .55, .5};
    default: return {.2, .2, .2};
  }
}

// ------------------------------------------------------------------ the hierarchy of boxes
void Tree::Build(const std::vector<Box3>& boxes) {
  nodes_.clear();
  order_.resize(boxes.size());
  for (size_t i = 0; i < boxes.size(); ++i) order_[i] = static_cast<int>(i);
  if (boxes.empty()) return;
  auto Bound = [&](int first, int count) {
    Box3 b = boxes[static_cast<size_t>(order_[static_cast<size_t>(first)])];
    for (int i = 1; i < count; ++i) {
      const Box3& q = boxes[static_cast<size_t>(order_[static_cast<size_t>(first + i)])];
      for (int a = 0; a < 3; ++a) { b.lo[a] = std::min(b.lo[a], q.lo[a]); b.hi[a] = std::max(b.hi[a], q.hi[a]); }
    }
    return b;
  };
  struct Task { int node, first, count; };
  std::vector<Task> todo{{0, 0, static_cast<int>(boxes.size())}};
  nodes_.push_back({});
  while (!todo.empty()) {
    const Task t = todo.back(); todo.pop_back();
    const Box3 b = Bound(t.first, t.count);
    nodes_[static_cast<size_t>(t.node)].b = b;
    if (t.count <= 4) { nodes_[static_cast<size_t>(t.node)].first = t.first; nodes_[static_cast<size_t>(t.node)].count = t.count; continue; }
    // halve by the middles along the axis on which they are spread the widest
    V3 lo{1e30, 1e30, 1e30}, hi{-1e30, -1e30, -1e30};
    for (int i = 0; i < t.count; ++i) {
      const V3 m = boxes[static_cast<size_t>(order_[static_cast<size_t>(t.first + i)])].Mid();
      for (int a = 0; a < 3; ++a) { lo[a] = std::min(lo[a], m[a]); hi[a] = std::max(hi[a], m[a]); }
    }
    const V3 s = hi - lo;
    const int a = s.x >= s.y && s.x >= s.z ? 0 : s.y >= s.z ? 1 : 2;
    const int half = t.count / 2;
    std::nth_element(order_.begin() + t.first, order_.begin() + t.first + half, order_.begin() + t.first + t.count, [&](int p, int q) {
      const Box3& P = boxes[static_cast<size_t>(p)]; const Box3& Q = boxes[static_cast<size_t>(q)];
      const double x = P.lo[a] + P.hi[a], y = Q.lo[a] + Q.hi[a];
      return x != y ? x < y : p < q;
    });
    const int child = static_cast<int>(nodes_.size());
    nodes_.push_back({}); nodes_.push_back({});
    nodes_[static_cast<size_t>(t.node)].first = child;
    nodes_[static_cast<size_t>(t.node)].count = 0;
    todo.push_back({child, t.first, half});
    todo.push_back({child + 1, t.first + half, t.count - half});
  }
}

// ------------------------------------------------------------------ bricks
int Along(const Frame& f, int dir) { const int d = AxisOf(dir) == 0 ? f.x : AxisOf(dir) == 1 ? f.y : f.z; return (dir & 1) ? Opposite(d) : d; }

Brick& Kit::Add(const Box3& b, Look look, int up) {
  Brick k;
  k.b = b; k.up = up;
  for (Look& l : k.look) l = look;
  bricks.push_back(k);
  return bricks.back();
}
Brick& Kit::Add(const Frame& f, V3 a, V3 b, Look look) { return Add(Round(f.At(a.x, a.y, a.z), f.At(b.x, b.y, b.z)), look, f.y); }
void Kit::Cover(const Frame& f, V3 a, V3 b, int dir, Look look, float shade) {
  Paint p;
  p.region = Round(f.At(a.x, a.y, a.z), f.At(b.x, b.y, b.z));
  p.dir = Along(f, dir);
  // deep enough to find the face, but no wider than it: a strip cut off its neighbour would be too thin to be kept, and leave a slit
  p.region.lo[AxisOf(p.dir)] -= 0.004;
  p.region.hi[AxisOf(p.dir)] += 0.004; p.look = look; p.up = f.y; p.shade = shade;
  paints.push_back(p);
}
void Kit::Panel(V3 at, int dir, int along, double w, double d, double lumens) {
  const int across = CrossDir(dir, along);
  const V3 n = DirOf(dir), u = DirOf(along), v = DirOf(across);
  const bool lit = lumens > 0;
  Brick k;
  k.b = Round(at - u * (w / 2) - v * (d / 2), at + u * (w / 2) + v * (d / 2) + n * 0.03);
  k.up = across;
  for (Look& l : k.look) l = Look::White;
  k.look[dir] = lit ? Look::Lamp : Look::LampOff;
  k.look[Opposite(dir)] = Look::None;
  k.body = false; k.indoors = true;
  bricks.push_back(k);
  if (lit) { Lamp l; l.at = at + n * 0.05; l.dir = dir; l.w = w; l.d = d; l.lumens = lumens; map.lamps.push_back(l); }
}

void Lay(Facet& f, int dir, int up) {
  f.tv = AxisOf(up) == AxisOf(dir) ? (AxisOf(up) == 0 ? 4 : 0) : up;
  f.tu = CrossDir(f.tv, dir);
}
Facet FaceOf(const Box3& b, int dir, int up, Look look) {
  Facet f;
  const int a = AxisOf(dir);
  int u = 0, v = 0;
  Across(a, u, v);
  f.o = b.lo;
  f.o[a] = (dir & 1) ? b.lo[a] : b.hi[a];
  f.u = u * 2; f.v = v * 2;
  f.w = b.hi[u] - b.lo[u]; f.h = b.hi[v] - b.lo[v];
  f.dir = dir; f.look = look;
  Lay(f, dir, up);
  return f;
}

/** What is left of a face after the cuts is kept down to this width (m): what is not leaves a slit as wide. */
constexpr double kThinnest = 5e-4;

void Merge(std::vector<Box3>& boxes) {
  // runs along one axis after another, until nothing joins any more
  auto Key = [](double v) { return std::llround(v * 1000); };
  for (int round = 0; round < 6; ++round) {
    const size_t before = boxes.size();
    for (int k = 0; k < 3; ++k) {
      const int a = (k + round) % 3;
      int u = 0, v = 0;
      Across(a, u, v);
      std::sort(boxes.begin(), boxes.end(), [&](const Box3& p, const Box3& q) {
        const std::array<long long, 5> x{Key(p.lo[u]), Key(p.hi[u]), Key(p.lo[v]), Key(p.hi[v]), Key(p.lo[a])};
        const std::array<long long, 5> y{Key(q.lo[u]), Key(q.hi[u]), Key(q.lo[v]), Key(q.hi[v]), Key(q.lo[a])};
        return x < y;
      });
      std::vector<Box3> out;
      for (const Box3& b : boxes) {
        if (!out.empty()) {
          Box3& p = out.back();
          if (Key(p.lo[u]) == Key(b.lo[u]) && Key(p.hi[u]) == Key(b.hi[u]) && Key(p.lo[v]) == Key(b.lo[v]) && Key(p.hi[v]) == Key(b.hi[v]) && Key(p.hi[a]) == Key(b.lo[a])) { p.hi[a] = b.hi[a]; continue; }
        }
        out.push_back(b);
      }
      boxes.swap(out);
    }
    if (boxes.size() == before) break;
  }
}

namespace {
/** Join faces that go on in each other, up to a size. */
void Join(std::vector<Facet>& facets) {
  auto Q = [](double v) { return std::llround(v * 1000); };
  auto Same = [&](const Facet& f) {
    return std::array<long long, 4>{f.dir * 64 + static_cast<int>(f.look), Q(f.o[AxisOf(f.dir)]), f.tv * 2 + (f.indoors ? 1 : 0), std::llround(static_cast<double>(f.shade) * 1000)};
  };
  for (int round = 0; round < 4; ++round) {
    const bool alongU = round % 2 == 0;
    std::vector<std::pair<std::array<long long, 7>, size_t>> order;
    for (size_t i = 0; i < facets.size(); ++i) {
      const Facet& f = facets[i];
      const auto k = Same(f);
      const double a = alongU ? f.o[AxisOf(f.v)] : f.o[AxisOf(f.u)], b = alongU ? f.h : f.w, c = alongU ? f.o[AxisOf(f.u)] : f.o[AxisOf(f.v)];
      order.push_back({{k[0], k[1], k[2], k[3], Q(a), Q(b), Q(c)}, i});
    }
    std::sort(order.begin(), order.end());
    std::vector<Facet> out;
    for (size_t i = 0; i < order.size(); ++i) {
      const Facet& f = facets[order[i].second];
      if (i) {
        const auto& x = order[i - 1].first; const auto& y = order[i].first;
        Facet& p = out.back();
        double& long1 = alongU ? p.w : p.h;
        const double end = (alongU ? p.o[AxisOf(p.u)] : p.o[AxisOf(p.v)]) + long1, more = alongU ? f.w : f.h, at = alongU ? f.o[AxisOf(f.u)] : f.o[AxisOf(f.v)];
        if (std::equal(x.begin(), x.begin() + 6, y.begin()) && Q(end) == Q(at) && long1 + more <= kMostFacet + 0.01) { long1 += more; continue; }
      }
      out.push_back(f);
    }
    const bool done = out.size() == facets.size();
    facets.swap(out);
    if (done && round > 0) break;
  }
}
} // namespace

void Kit::Finish() {
  std::vector<Box3> all, painted;
  for (const Brick& k : bricks) all.push_back(k.b);
  for (const Paint& p : paints) painted.push_back(p.region);
  Tree near, cover;
  near.Build(all);
  cover.Build(painted);
  map.solids.clear();
  for (const Brick& k : bricks) if (k.body) { Solid s; s.b = k.b; s.ground = k.ground; map.solids.push_back(s); }
  {
    std::vector<Box3> b;
    for (const Solid& s : map.solids) b.push_back(s.b);
    map.solidTree.Build(b);
  }
  map.facets.clear();
  std::vector<Rect2> open, next;
  struct Piece { Rect2 r; int paint; };
  std::vector<Piece> pieces, cut;
  for (size_t i = 0; i < bricks.size(); ++i) {
    const Brick& k = bricks[i];
    for (int dir = 0; dir < kDirs; ++dir) {
      if (k.look[dir] == Look::None) continue;
      const int a = AxisOf(dir);
      int u = 0, v = 0;
      Across(a, u, v);
      const double at = (dir & 1) ? k.b.lo[a] : k.b.hi[a], out = at + SignOf(dir) * 5e-4;
      open.assign(1, {k.b.lo[u], k.b.lo[v], k.b.hi[u], k.b.hi[v]});
      Box3 slab = k.b;
      slab.lo[a] = at - 0.002; slab.hi[a] = at + 0.002;
      near.Near(slab, [&](int j) {
        if (static_cast<size_t>(j) == i) return true;
        const Brick& q = bricks[static_cast<size_t>(j)];
        const double same = (dir & 1) ? q.b.lo[a] : q.b.hi[a];
        const bool under = q.b.lo[a] < out && q.b.hi[a] > out;
        // two faces in one plane: the later brick lies over the earlier one
        const bool twin = std::fabs(same - at) < 3e-4 && static_cast<size_t>(j) > i && q.look[dir] != Look::None;
        if (!under && !twin) return true;
        next.clear();
        for (const Rect2& r : open) Cut(r, {q.b.lo[u], q.b.lo[v], q.b.hi[u], q.b.hi[v]}, next);
        open.swap(next);
        return !open.empty();
      });
      if (open.empty()) continue;
      std::vector<int> on;
      const bool wall = k.look[dir] >= Look::Blue && k.look[dir] <= Look::Tiles; // what stands in a room is not papered with it
      if (wall) cover.Near(slab, [&](int j) {
        const Paint& p = paints[static_cast<size_t>(j)];
        if (p.dir == dir && p.region.lo[a] < at && p.region.hi[a] > at) on.push_back(j);
        return true;
      });
      std::sort(on.begin(), on.end());
      pieces.clear();
      for (const Rect2& r : open) pieces.push_back({r, -1});
      for (int j : on) {
        const Box3& g = paints[static_cast<size_t>(j)].region;
        const Rect2 c{g.lo[u], g.lo[v], g.hi[u], g.hi[v]};
        cut.clear();
        for (const Piece& p : pieces) {
          next.clear();
          if (Cut(p.r, c, next)) cut.push_back({{std::max(p.r.u0, c.u0), std::max(p.r.v0, c.v0), std::min(p.r.u1, c.u1), std::min(p.r.v1, c.v1)}, j});
          for (const Rect2& r : next) cut.push_back({r, p.paint});
        }
        pieces.swap(cut);
      }
      for (const Piece& p : pieces) {
        if (p.r.u1 - p.r.u0 < kThinnest || p.r.v1 - p.r.v0 < kThinnest) continue;
        const Paint* c = p.paint >= 0 ? &paints[static_cast<size_t>(p.paint)] : nullptr;
        if (c && c->look == Look::None) continue;
        const int nu = std::max(1, static_cast<int>(std::ceil((p.r.u1 - p.r.u0) / kMostFacet - 1e-9)));
        const int nv = std::max(1, static_cast<int>(std::ceil((p.r.v1 - p.r.v0) / kMostFacet - 1e-9)));
        const double du = (p.r.u1 - p.r.u0) / nu, dv = (p.r.v1 - p.r.v0) / nv;
        for (int x = 0; x < nu; ++x)
          for (int y = 0; y < nv; ++y) {
            Facet f;
            f.o[a] = at; f.o[u] = p.r.u0 + x * du; f.o[v] = p.r.v0 + y * dv;
            f.u = u * 2; f.v = v * 2; f.w = du; f.h = dv; f.dir = dir;
            f.look = c ? c->look : k.look[dir];
            f.shade = c ? c->shade : k.shade;
            f.indoors = c ? c->indoors : k.indoors;
            Lay(f, dir, c ? c->up : k.up);
            map.facets.push_back(f);
          }
      }
    }
  }
  Join(map.facets);
}

} // namespace drift
} // namespace yr
