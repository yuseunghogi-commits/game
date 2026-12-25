// Checks of the shapes the levels share: what is rounded, moulded, sewn or hung. Each is made by itself, in many sizes, and has
// to be whole from every side. And of the walls over openings, which have to go on in one plane.
#include "PlanMeshChecks.h"

#include "../../Source/YellowRooms/Meshing/Private/Mesh/YRCloth.h"
#include "../../Source/YellowRooms/Meshing/Private/Mesh/YRDressing.h"
#include "../../Source/YellowRooms/Meshing/Private/Mesh/YRMeshParts.h"
#include "../../Source/YellowRooms/Meshing/Private/Mesh/YRShopWindow.h"
#include "../../Source/YellowRooms/Meshing/Private/Mesh/YRTill.h"
#include "../../Source/YellowRooms/Meshing/Private/Mesh/YRVending.h"
#include "DoubledChecks.h"

#include "Core/YRBays.h"
#include "Core/YRMall.h"
#include "Core/YRMetro.h"
#include "Core/YRMuseum.h"
#include "Core/YRPort.h"

using namespace yr;
using namespace yr::mesh;
using namespace yr::mesh::parts;
using planchecks::PieceIsSound;

namespace {
constexpr double kHalfTurn = 3.14159265358979323846;

/** Somewhere in the world, turned any way about the upright: mistakes that show only there would hide in the plain frame. */
Base Somewhere(Rng& r) { return Standing(r.Range(20, 300), r.Range(20, 300), r.Range(0, 2 * kHalfTurn)).On(0, r.Range(-1, 3), 0); }

/** Every corner of a piece in the frame it was made in; `solid`: without the marks it leaves around it. */
std::vector<V3> Corners(const Piece& p, const Base& b, bool solid = false) {
  std::vector<V3> all;
  for (const Buffer& f : p.surf)
    for (size_t k = 0; k < f.Verts() && !(solid && &f == &p.surf[static_cast<size_t>(Surface::Stain)]); ++k) {
      const V3 d = Sub({f.pos[k * 3], f.pos[k * 3 + 1], f.pos[k * 3 + 2]}, b.o);
      all.push_back({Dot(d, b.x), Dot(d, b.y), Dot(d, b.z)});
    }
  return all;
}
struct Extent { V3 lo{1e9, 1e9, 1e9}, hi{-1e9, -1e9, -1e9}; };
Extent Of(const std::vector<V3>& all) {
  Extent e;
  for (const V3& q : all) {
    e.lo = {std::min(e.lo.x, q.x), std::min(e.lo.y, q.y), std::min(e.lo.z, q.z)};
    e.hi = {std::max(e.hi.x, q.x), std::max(e.hi.y, q.y), std::max(e.hi.z, q.z)};
  }
  return e;
}
size_t Triangles(const Piece& p) { size_t n = 0; for (const Buffer& b : p.surf) n += b.Tris(); return n; }

/** Edges only one triangle has, corners in one place (to `near` of each other) counted as one: none, and light cannot fall into a body.
    `lowest` leaves out those that lie at its foot. */
int OpenEdges(const Buffer& b, double near, double lowest = -1e9) {
  std::map<std::array<long, 3>, int> at;
  std::vector<int> id(b.Verts());
  std::vector<double> high;
  for (size_t k = 0; k < b.Verts(); ++k) {
    const std::array<long, 3> key{std::lround(b.pos[k * 3] / near), std::lround(b.pos[k * 3 + 1] / near), std::lround(b.pos[k * 3 + 2] / near)};
    const auto put = at.emplace(key, static_cast<int>(at.size()));
    if (put.second) high.push_back(b.pos[k * 3 + 1]);
    id[k] = put.first->second;
  }
  std::map<std::pair<int, int>, int> edges;
  for (size_t t = 0; t < b.Tris(); ++t)
    for (size_t k = 0; k < 3; ++k) {
      const int i = id[b.idx[t * 3 + k]], j = id[b.idx[t * 3 + (k + 1) % 3]];
      if (i != j) edges[{std::min(i, j), std::max(i, j)}] += i < j ? 1 : -1;
    }
  int open = 0;
  for (const auto& e : edges) open += e.second != 0 && (high[static_cast<size_t>(e.first.first)] > lowest || high[static_cast<size_t>(e.first.second)] > lowest);
  return open;
}
} // namespace

TEST(soft_boxes_are_round_at_their_edges) {
  Rng r(20190513);
  double far = 0;
  size_t most = 0;
  for (int k = 0; k < 300; ++k) {
    Piece p;
    const Base b = Somewhere(r);
    const double w = r.Range(.02, 2.4), h = r.Range(.02, 1.2), d = r.Range(.02, 1.2), x0 = r.Range(-1, 1), y0 = r.Range(0, 1), z0 = r.Range(-1, 1), asked = r.Range(.002, .16);
    const double q = std::min(asked, std::min(std::min(w / 2, d / 2), h));
    Writer c = W(p, Surface::Cloth);
    Soft(c, b, x0, y0, z0, x0 + w, y0 + h, z0 + d, asked);
    PieceIsSound(p, "box");
    most = std::max(most, Triangles(p));
    const std::vector<V3> all = Corners(p, b);
    const Extent e = Of(all);
    CHECK(std::fabs(e.lo.x - x0) < 1e-3 && std::fabs(e.hi.x - x0 - w) < 1e-3 && std::fabs(e.lo.y - y0) < 1e-3 && std::fabs(e.hi.y - y0 - h) < 1e-3 && std::fabs(e.lo.z - z0) < 1e-3 && std::fabs(e.hi.z - z0 - d) < 1e-3,
          "%.3f x %.3f x %.3f, r %.3f", w, h, d, asked);
    // how far corners and the middles of triangles are from the box they stand for
    const auto off = [&](V3 a) {
      const auto over = [&](double v, double lo, double hi) { return std::max(0.0, std::max(lo - v, v - hi)); };
      const double u = over(a.x, x0 + q, x0 + w - q), v = std::max(0.0, a.y - (y0 + h - q)), t = over(a.z, z0 + q, z0 + d - q), out = std::sqrt(u * u + v * v + t * t);
      return std::fabs(out - q);
    };
    size_t first = 0;
    for (const Buffer& f : p.surf) {
      for (size_t t = 0; t < f.Tris(); ++t) {
        const V3 i = all[first + f.idx[t * 3]], j = all[first + f.idx[t * 3 + 1]], m = all[first + f.idx[t * 3 + 2]];
        far = std::max(far, off({(i.x + j.x + m.x) / 3, (i.y + j.y + m.y) / 3, (i.z + j.z + m.z) / 3}));
      }
      first += f.Verts();
    }
    CHECK(OpenEdges(p.surf[static_cast<size_t>(Surface::Cloth)], 2e-4, b.o.y + y0 + 1e-3) == 0, "open above its foot: %.3f x %.3f x %.3f, r %.3f", w, h, d, asked);
  }
  std::printf("    at most %.2f mm from round, at most %zu triangles\n", far * 1000, most);
  CHECK(far < .002, "%.2f mm", far * 1000);
  CHECK(most < 900, "%zu", most);
}

/** What is stuffed: whole but for the side it lies on, fuller in its middle than at its rim, and no larger than it says. */
TEST(cushions_and_bedclothes) {
  Rng r(77);
  for (int t = 0; t < 60; ++t) {
    const Base b = Somewhere(r);
    const double wide = r.Range(.3, .9), deep = r.Range(.3, .8), high = r.Range(.08, .2), crown = r.Range(.01, .05);
    const bool cord = r.Chance(.5);
    {
      Piece p;
      Writer w = W(p, Surface::Cloth);
      Puffed(w, b, -wide / 2, 0, -deep / 2, wide / 2, high, deep / 2, .03, crown, cord);
      const Extent e = Of(Corners(p, b));
      PieceIsSound(p, "a cushion");
      CHECK(e.hi.y > high + crown * .5 && e.hi.y < high + crown + .02 && e.hi.x < wide / 2 + crown * .5 + .012 && e.lo.z > -deep / 2 - crown * .5 - .012, "a cushion %.2f by %.2f by %.2f ends at %.3f %.3f %.3f", wide, deep, high, e.hi.x, e.hi.y, -e.lo.z);
    }
    {
      Piece p;
      Writer w = W(p, Surface::Cloth);
      Pillow(w, b, wide, deep, high);
      const Extent e = Of(Corners(p, b));
      PieceIsSound(p, "a pillow");
      CHECK(e.hi.x < wide / 2 + .03 && e.lo.x > -wide / 2 - .03 && e.hi.y - e.lo.y < high + .03 && e.hi.y - e.lo.y > high * .6, "a pillow %.2f wide and %.2f high is %.3f and %.3f", wide, high, e.hi.x - e.lo.x, e.hi.y - e.lo.y);
    }
    {
      Piece p;
      Writer w = W(p, Surface::Cloth);
      const double half = r.Range(.45, .95), y0 = .16, y1 = r.Range(.45, .62), z0 = -r.Range(.3, .6), z1 = r.Range(.7, 1.0);
      Spread(w, b, half, y0, y1, z0, z1, static_cast<uint32_t>(t));
      const Extent e = Of(Corners(p, b));
      PieceIsSound(p, "bedclothes");
      CHECK(e.lo.y > .02 && e.lo.y < y0 + .12 && e.hi.y > y1 - .02 && e.hi.y < y1 + .12 && e.hi.x > half - .02 && e.hi.x < half + .12, "bedclothes hang from %.2f to %.2f, %.2f to each side", e.hi.y, e.lo.y, e.hi.x);
    }
  }
}

/** Folds hang where they are told to: between their ends, no deeper than they may be, and none like the next. */
TEST(curtains_hang_in_folds) {
  Rng r(91);
  int alike = 0, pairs = 0;
  for (int t = 0; t < 80; ++t) {
    const Base b = Somewhere(r);
    Pleats g;
    g.folds = 2 + r.Int(9);
    g.deep = r.Range(.012, .05);
    g.look = static_cast<uint32_t>(r.Int(1000000));
    g.both = r.Chance(.5);
    g.points = 6 + 2 * r.Int(3);
    g.rows = 1 + r.Int(6);
    const double x0 = r.Range(-1, 0), x1 = x0 + g.folds * r.Range(.07, .25), y0 = r.Range(0, .5), y1 = y0 + r.Range(.8, 2.4);
    Piece p;
    Folds(W(p, Surface::Cloth), b, x0, x1, y0, y1, g);
    PieceIsSound(p, "a curtain");
    const std::vector<V3> all = Corners(p, b);
    const Extent e = Of(all);
    CHECK(all.size() == static_cast<size_t>((g.folds * g.points + 1) * (g.rows + 1) * (g.both ? 2 : 1)), "%zu corners", all.size());
    CHECK(std::abs(e.lo.x - x0) < 1e-4 && std::abs(e.hi.x - x1) < 1e-4 && e.lo.y > y0 - 1e-4 && e.lo.y < y0 + .012 && std::abs(e.hi.y - y1) < 1e-4, "from %.3f to %.3f, and %.3f to %.3f up", e.lo.x, e.hi.x, e.lo.y, e.hi.y);
    CHECK(e.hi.z < g.deep + 1e-4 && e.lo.z > -g.deep - 1e-4 && e.hi.z > g.deep * .5, "%.4f to %.4f deep of %.4f", e.lo.z, e.hi.z, g.deep);
    // how far apart the folds are at its foot: they do not repeat
    std::vector<double> front;
    const size_t wide = static_cast<size_t>(g.folds * g.points + 1), foot = wide * static_cast<size_t>(g.rows);
    for (int k = 0; k < g.folds; ++k) {
      size_t best = foot + static_cast<size_t>(k * g.points);
      for (size_t i = best; i <= foot + static_cast<size_t>((k + 1) * g.points); ++i) if (all[i].z > all[best].z) best = i;
      front.push_back(all[best].x);
    }
    for (size_t k = 2; k < front.size(); ++k, ++pairs) alike += std::abs((front[k] - front[k - 1]) - (front[k - 1] - front[k - 2])) < 1e-4;
  }
  CHECK(pairs > 200 && alike < pairs / 50, "%d of %d folds stand as far from the next as from the last", alike, pairs);
}

TEST(sheets_are_pressed_into_shape) {
  Rng r(7);
  for (int k = 0; k < 60; ++k) {
    Piece p;
    const Base b = Somewhere(r);
    const int across = 5 + r.Int(12), rows = 5 + r.Int(20);
    const double wide = r.Range(.3, .6), deep = r.Range(.3, .9), dish = r.Range(0, .08), bend = r.Range(-.1, .1), thick = r.Range(.003, .012);
    std::vector<V3> at;
    for (int j = 0; j < rows; ++j)
      for (int i = 0; i < across; ++i) {
        const double u = static_cast<double>(i) / (across - 1) * 2 - 1, v = static_cast<double>(j) / (rows - 1);
        at.push_back({u * wide / 2, v * deep, dish * (u * u - 1) + bend * std::sin(v * kHalfTurn)});
      }
    Writer w = W(p, Surface::Metal);
    Moulded(w, b, at, across, thick);
    PieceIsSound(p, "sheet");
    const Extent e = Of(Corners(p, b));
    CHECK(e.hi.x - e.lo.x < wide + .05 && e.hi.y - e.lo.y < deep + .05, "%.3f of %.3f, %.3f of %.3f", e.hi.x - e.lo.x, wide, e.hi.y - e.lo.y, deep);
    CHECK(OpenEdges(p.surf[static_cast<size_t>(Surface::Metal)], 2e-4) == 0, "%d edges open", OpenEdges(p.surf[static_cast<size_t>(Surface::Metal)], 2e-4));
  }
}

TEST(bent_stock_is_one_closed_skin) {
  Rng r(5);
  double off = 0;
  for (int k = 0; k < 120; ++k) {
    Piece p;
    const Base b = Somewhere(r);
    // a way that bends all ways, never sharper than its thickness allows
    const double thick = r.Range(.002, .05), step = thick * 2.4;
    std::vector<V3> way{b.o};
    std::vector<double> t{0};
    double yaw = r.Range(0, 6), pitch = r.Range(-1, 1);
    for (int i = 0, n = 4 + r.Int(20); i < n; ++i) {
      yaw += r.Range(-.7, .7);
      pitch += r.Range(-.5, .5);
      way.push_back(Add(way.back(), {std::cos(pitch) * std::cos(yaw), std::sin(pitch), std::cos(pitch) * std::sin(yaw)}, step));
      t.push_back(thick * r.Range(.8, 1.0));
    }
    t.back() = 0;
    Writer w = W(p, Surface::Gloss);
    Winding(w, way, t, 8);
    PieceIsSound(p, "bent stock");
    const Buffer& skin = p.surf[static_cast<size_t>(Surface::Gloss)];
    CHECK(OpenEdges(skin, .0001) == 0, "its skin is open");
    // every corner as far from its way as it is thick there
    for (size_t v = 0, sides = skin.Verts() / way.size(); v < skin.Verts(); ++v) {
      const V3 d = Sub({skin.pos[v * 3], skin.pos[v * 3 + 1], skin.pos[v * 3 + 2]}, way[v / sides]);
      off = std::max(off, std::abs(std::sqrt(Dot(d, d)) - t[v / sides]));
    }
  }
  CHECK(off < 1e-4, "%.6f m off", off);
}

TEST(clothes_hang_from_their_hook) {
  Rng r(11);
  size_t most = 0;
  for (int k = 0; k < 250; ++k) {
    Piece p;
    const Base b = Somewhere(r);
    const Worn what = static_cast<Worn>(k % 5);
    const double size = r.Range(.55, 1.05), l = (what == Worn::Coat ? r.Range(.95, 1.2) : what == Worn::Dress ? r.Range(.85, 1.15) : r.Range(.6, .8)) * size, back = -r.Range(.018, .10);
    Hangs(p, b, what, l, size, back, {static_cast<float>(r.Range(.05, .95)), static_cast<float>(r.Range(.05, .95)), static_cast<float>(r.Range(.05, .95))}, r);
    PieceIsSound(p, "garment");
    const Extent e = Of(Corners(p, b));
    CHECK(e.lo.y < -l * .85 && e.lo.y > -l * 1.25 - .12 && e.hi.y < .14, "kind %d, %.2f long: from %.2f to %.2f", k % 5, l, e.lo.y, e.hi.y);
    CHECK(e.lo.z > back - .005, "kind %d goes %.1f mm into what is behind it", k % 5, (back - e.lo.z) * 1000);
    CHECK(e.hi.x < .48 && e.lo.x > -.48 && e.hi.z < .35, "kind %d is %.2f wide and stands out by %.2f", k % 5, e.hi.x - e.lo.x, e.hi.z);
    most = std::max(most, Triangles(p));
  }
  std::printf("    at most %zu triangles\n", most);
  CHECK(most < 5000, "%zu", most);
}

TEST(clothes_shoes_and_sacks_are_whole) {
  Rng r(13);
  size_t most[4] = {};
  for (int k = 0; k < 160; ++k) {
    const Base b = Somewhere(r);
    const Tint t{static_cast<float>(r.Range(.05, .95)), static_cast<float>(r.Range(.05, .95)), static_cast<float>(r.Range(.05, .95))};
    Piece rail, shoes, sack, bag;
    const double l = r.Range(.5, 1.2);
    OnRail(rail, b, l, k % 2 == 0, t, r.Range(.7, 1), r);
    PieceIsSound(rail, "garment on a rail");
    const Extent a = Of(Corners(rail, b));
    CHECK(a.hi.y < .06 && a.lo.y < -l * .8 && a.lo.y > -l * 1.2 - .12, "%.2f long: from %.2f to %.2f", l, a.lo.y, a.hi.y);

    const double foot = r.Range(.18, .3);
    Shoes(shoes, b, foot, k % 2 == 0, t, r.Range(.7, 1), r);
    PieceIsSound(shoes, "shoes");
    const Extent s = Of(Corners(shoes, b));
    CHECK(s.lo.y > -1e-3 && s.lo.y < .004 && s.hi.y < foot * .75 && s.hi.z - s.lo.z < foot * 1.5, "%.2f long: %.3f to %.3f high, %.3f deep", foot, s.lo.y, s.hi.y, s.hi.z - s.lo.z);

    const double high = r.Range(.18, .23);
    Writer c = W(sack, Surface::Cloth);
    Paint(c, t);
    Sack(c, b, high, r);
    PieceIsSound(sack, "sack");
    const Extent q = Of(Corners(sack, b));
    CHECK(q.lo.y > 0 && q.lo.y < .012 && q.hi.y > high * .9 && q.hi.y < high * 1.2 && q.hi.x < .2 && q.lo.x > -.2 && q.lo.z > -.32 && q.hi.z < .28, "%.2f high: %.3f to %.3f", high, q.lo.y, q.hi.y);
    CHECK(OpenEdges(sack.surf[static_cast<size_t>(Surface::Cloth)], 1e-4) == 0, "%d edges open", OpenEdges(sack.surf[static_cast<size_t>(Surface::Cloth)], 1e-4));

    Holdall h{r.Range(.22, .32), r.Range(.24, .34), r.Range(.12, .17), r.Range(0, 6)};
    h.Put(bag, b, t, {.05f, .05f, .05f}, k % 2 == 0);
    PieceIsSound(bag, "bag");
    const Extent g = Of(Corners(bag, b));
    CHECK(g.lo.y > -.01 && g.hi.y < h.high + .12 && g.hi.x < h.half + .05 && g.lo.x > -h.half - .05, "%.2f high: %.3f to %.3f", h.high, g.lo.y, g.hi.y);
    const Piece* of[4] = {&rail, &shoes, &sack, &bag};
    for (size_t i = 0; i < 4; ++i) most[i] = std::max(most[i], Triangles(*of[i]));
  }
  std::printf("    at most %zu triangles on a rail, %zu a pair of shoes, %zu a sack, %zu a bag\n", most[0], most[1], most[2], most[3]);
  CHECK(most[0] < 1500 && most[1] < 1500 && most[2] < 2500 && most[3] < 5000, "%zu %zu %zu %zu", most[0], most[1], most[2], most[3]);
}

TEST(veiled_figures_stand_on_their_feet) {
  Rng r(17);
  size_t most = 0;
  for (int k = 0; k < 90; ++k) {
    Piece p;
    const Base b = Somewhere(r);
    const double s = r.Range(.35, 1.2), from = k % 3 == 2 ? r.Range(1.0, 1.25) : 0;
    Writer w = W(p, Surface::Plaster);
    Veiled(w, b, s, from, r);
    PieceIsSound(p, "figure");
    const Extent e = Of(Corners(p, b));
    CHECK(e.lo.y < (from + .02) * s && e.lo.y > (from - (from > 0 ? .06 : .02)) * s && std::fabs(e.hi.y - 1.84 * s) < .06 * s, "size %.2f from %.2f: %.3f to %.3f", s, from, e.lo.y, e.hi.y);
    CHECK(e.hi.x < .42 * s && e.lo.x > -.42 * s && e.hi.z < .42 * s && e.lo.z > -.42 * s, "size %.2f: %.2f wide, %.2f deep", s, e.hi.x - e.lo.x, e.hi.z - e.lo.z);
    CHECK(OpenEdges(p.surf[static_cast<size_t>(Surface::Plaster)], 1e-4, b.o.y + from * s + .01) == 0, "%d edges open", OpenEdges(p.surf[static_cast<size_t>(Surface::Plaster)], 1e-4, b.o.y + from * s + .01));
    most = std::max(most, Triangles(p));
  }
  std::printf("    at most %zu triangles\n", most);
  CHECK(most < 16000, "%zu", most);
}

/** Cars, each alone: whole, inside the floor and under the height they are said to take up, on their four wheels; and one can look through them. */
TEST(cars_are_whole_and_seen_through) {
  size_t most = 0;
  int out = 0, high = 0, seen = 0, dusty = 0, corners = 0;
  std::map<int, double> panes[2];
  for (int kind = 0; kind < static_cast<int>(CarKind::Count); ++kind)
    for (uint32_t n = 0; n < 12; ++n) {
      Car c;
      c.kind = static_cast<CarKind>(kind);
      c.look = Hash(n, static_cast<uint32_t>(kind), 4021);
      c.nose = n % 2 ? 1 : -1;
      c.x = 40 + 3 * n; c.z = 90 - 2 * n;
      Piece p;
      CarPiece(p, c);
      PieceIsSound(p, "car");
      const double twice = doubled::Area(p);
      CHECK(twice < 4e-3, "kind %d look %u: %.4f m2 lie in one place", kind, n, twice);
      CHECK(uvchecks::CoatsUnclear(p) == 0, "kind %d look %u", kind, n);
      most = std::max(most, Triangles(p));
      const Rect f = CarRect(c);
      const double top = bays::SizeOf(c.kind).height, t = bays::CarTurn(c), ct = std::cos(t) * c.nose, st = std::sin(t) * c.nose;
      double crown = 0;
      int wheels = 0; // which of them reach the floor
      for (int s = 0; s < kSurfaces; ++s) {
        const Buffer& b = p.surf[s];
        for (size_t k = 0; k < b.Verts(); ++k) {
          const double x = b.pos[k * 3], y = b.pos[k * 3 + 1], z = b.pos[k * 3 + 2];
          out += !f.Contains(x, z, .03) || y > top + .02 || y < -.005;
          crown = std::max(crown, y);
          if (y < .012) wheels |= 1 << ((((x - c.x) * ct + (z - c.z) * st > 0) ? 1 : 0) + ((-(x - c.x) * st + (z - c.z) * ct > 0) ? 2 : 0));
          ++corners;
        }
      }
      high += crown < .93 * top;
      const Buffer& g = p.surf[static_cast<int>(Surface::CarGlass)];
      if (c.kind == CarKind::Covered) { CHECK(g.Empty(), "a pane in a cover"); continue; }
      CHECK(wheels == 15, "kind %d look %u stands on wheels %d", kind, n, wheels);
      // every pane has its two sides; how much dust is on them
      double side[2] = {0, 0}, dust = 0;
      for (size_t k = 0; k < g.Tris(); ++k) {
        const uint32_t* i = &g.idx[k * 3];
        const auto at = [&](uint32_t q) { return V3{g.pos[q * 3], g.pos[q * 3 + 1], g.pos[q * 3 + 2]}; };
        const V3 q = Cross(Sub(at(i[1]), at(i[0])), Sub(at(i[2]), at(i[0])));
        const double area = std::sqrt(Dot(q, q)) / 2;
        const V3 m = at(i[0]), away{m.x - c.x, .3, m.z - c.z};
        const double facing = g.nrm[i[0] * 3] * away.x + g.nrm[i[0] * 3 + 1] * away.y + g.nrm[i[0] * 3 + 2] * away.z;
        side[facing > 0 ? 0 : 1] += area;
        dust += area * g.col[i[0] * 4 + 3];
      }
      panes[0][kind] += side[0] / 12; panes[1][kind] += side[1] / 12;
      dust /= side[0] + side[1];
      dusty += dust < .05 || dust > .75;
      // a line from before the car to behind it, between its front seats: nothing in the way but glass
      if (c.kind == CarKind::Van) continue;
      const double y = c.kind == CarKind::Estate || c.kind == CarKind::Hatchback ? 1.20 : 1.17;
      const V3 from{c.x + ct * 5, y, c.z + st * 5}, way{-ct * 10, 0, -st * 10};
      int through = 0, blocked = 0;
      for (int s = 0; s < kSurfaces; ++s) {
        const Buffer& b = p.surf[s];
        for (size_t k = 0; k < b.Tris(); ++k) {
          const auto at = [&](size_t q) { const uint32_t i = b.idx[k * 3 + q]; return V3{b.pos[i * 3], b.pos[i * 3 + 1], b.pos[i * 3 + 2]}; };
          const V3 a = at(0), e = Sub(at(1), a), h = Sub(at(2), a), q = Cross(way, h);
          const double det = Dot(e, q);
          if (std::abs(det) < 1e-12) continue;
          const V3 r = Sub(from, a), w = Cross(r, e);
          const double u = Dot(r, q) / det, v = Dot(way, w) / det, l = Dot(h, w) / det;
          if (u < 0 || v < 0 || u + v > 1 || l < 0 || l > 1) continue;
          (s == static_cast<int>(Surface::CarGlass) ? through : blocked) += 1;
        }
      }
      seen += blocked == 0 && through >= 4;
      if (blocked || through < 4) std::printf("    kind %d look %u: %d in the way, %d faces of glass\n", kind, n, blocked, through);
    }
  std::printf("    at most %zu triangles; panes from outside and from inside:", most);
  for (int k = 0; k < static_cast<int>(CarKind::Covered); ++k) { std::printf(" %.2f/%.2f", panes[0][k], panes[1][k]); CHECK(panes[0][k] > (k == static_cast<int>(CarKind::Van) ? 1.2 : 2.0) && panes[1][k] > .8 * panes[0][k] - .4, "kind %d: %.2f and %.2f m2 of glass", k, panes[0][k], panes[1][k]); }
  std::printf(" m2\n");
  CHECK(corners > 100000 && out == 0 && high == 0, "%d corners: %d outside, %d too low", corners, out, high);
  CHECK(seen == 36 && dusty == 0, "%d of 36 can be seen through, %d with too little or too much dust", seen, dusty);
  CHECK(most < 32000, "%zu triangles in a car", most);
}

/** m2 of what glows of its own. */
double Glowing(const Piece& p) {
  double sum = 0;
  for (const Surface of : {Surface::Display, Surface::SignBox, Surface::TubeLens, Surface::WarmTube}) {
    const Buffer& b = p.surf[static_cast<size_t>(of)];
    for (size_t t = 0; t < b.Tris(); ++t) {
      const auto at = [&](size_t k) { const uint32_t i = b.idx[t * 3 + k]; return V3{b.pos[i * 3], b.pos[i * 3 + 1], b.pos[i * 3 + 2]}; };
      const V3 q = Cross(Sub(at(1), at(0)), Sub(at(2), at(0)));
      sum += std::sqrt(Dot(q, q)) / 2 * b.col[b.idx[t * 3] * 4 + 3];
    }
  }
  return sum;
}

/** What a shop shows stands in the box behind its pane: whatever it sells, however wide and deep the box, in every age. And it empties with the years. */
TEST(shop_windows_keep_behind_their_glass) {
  Rng r(312);
  size_t most = 0;
  double far = 0, worst = 0;
  for (int what = 0; what < static_cast<int>(Wares::Count); ++what) {
    size_t left[4] = {0, 0, 0, 0};
    for (int t = 0; t < 10; ++t) {
      Vitrine v;
      v.b = Somewhere(r);
      const double wide = r.Range(1.1, 4.4), mid = r.Range(-.6, .6);
      v.x0 = mid - wide / 2; v.x1 = mid + wide / 2;
      v.back = t < 2 ? .004 : -r.Range(.05, .62);
      v.look = static_cast<uint32_t>(r.Int(1000000));
      for (v.age = 0; v.age < 4; ++v.age) {
        Piece p;
        FillWindow(p, v, static_cast<Wares>(what));
        PieceIsSound(p, "a shop window");
        CHECK(p.collision.empty() && uvchecks::CoatsUnclear(p) == 0, "kind %d", what);
        const Extent e = Of(Corners(p, v.b, true));
        const double out = std::max({v.x0 - e.lo.x, e.hi.x - v.x1, e.hi.y - mall::kPaneHead, mall::kPaneFoot - e.lo.y, v.back - .012 - e.lo.z, e.hi.z - v.glass + .003});
        far = std::max(far, out);
        CHECK(out < 1e-3, "kind %d in age %d, %.2f wide, back %.2f: %.3f to %.3f, %.3f to %.3f high, %.3f to %.3f deep", what, v.age, wide, v.back, e.lo.x - v.x0, e.hi.x - v.x1, e.lo.y, e.hi.y, e.lo.z, e.hi.z);
        const Extent shades = Of(Corners(p, v.b)); // what they darken: it would show in the room behind the wall
        CHECK(shades.lo.z > v.back - .012 && shades.hi.z < v.glass, "kind %d in age %d, back %.2f: shades from %.3f to %.3f", what, v.age, v.back, shades.lo.z, shades.hi.z);
        const double twice = doubled::Area(p);
        worst = std::max(worst, twice);
        CHECK(twice < .004, "kind %d in age %d: %.4f m2 lie in one place", what, v.age, twice);
        const size_t n = Triangles(p);
        most = std::max(most, n);
        left[v.age] += n;
      }
    }
    CHECK(left[0] >= left[1] && left[1] > left[3] && left[2] > left[3], "kind %d: %zu, %zu, %zu, %zu triangles in the four ages", what, left[0], left[1], left[2], left[3]);
  }
  std::printf("    at most %zu triangles, %.1f mm out of its box, %.4f m2 in one place\n", most, far * 1000, worst);
  CHECK(most < 90000, "%zu triangles in a window", most);
}

/** Machines and booths: in their box, whole, to be looked into, and shining when they are said to. */
TEST(machines_and_booths_keep_to_their_boxes) {
  Rng r(77);
  size_t most[2] = {0, 0};
  double worst = 0;
  for (int t = 0; t < 72; ++t) {
    Vendor m;
    m.f = Somewhere(r);
    m.age = t % 4;
    m.lit = m.age < 3 && t % 3 ? 1 : 0;
    m.look = static_cast<uint32_t>(r.Int(1000000));
    Piece p;
    VendingMachine(p, m);
    PieceIsSound(p, "a machine");
    CHECK(uvchecks::CoatsUnclear(p) == 0, "a machine's coat");
    Extent e = Of(Corners(p, m.f, true));
    CHECK(e.lo.x > -m.w / 2 - .012 && e.hi.x < m.w / 2 + .012 && e.lo.y > -1e-3 && e.hi.y < m.h + .012 && e.lo.z > -m.d - .012 && e.hi.z < (m.age < 3 ? .065 : .10), "machine %u in age %d: %.3f to %.3f, %.3f to %.3f high, %.3f to %.3f deep", m.look, m.age, e.lo.x, e.hi.x, e.lo.y, e.hi.y, e.lo.z, e.hi.z);
    double twice = doubled::Area(p);
    worst = std::max(worst, twice);
    CHECK(twice < .004, "machine %u in age %d: %.4f m2 lie in one place", m.look, m.age, twice);
    CHECK((Glowing(p) > .15) == (m.lit > 0), "machine %u in age %d shines %.3f m2, lit %.0f", m.look, m.age, Glowing(p), m.lit);
    most[0] = std::max(most[0], Triangles(p));
    Kiosk k;
    k.b = Somewhere(r);
    k.age = t % 4;
    k.lit = k.age < 3 && t % 3 ? 1 : 0;
    k.look = static_cast<uint32_t>(r.Int(1000000));
    Piece q;
    TicketBooth(q, k);
    PieceIsSound(q, "a booth");
    CHECK(uvchecks::CoatsUnclear(q) == 0, "a booth's coat");
    e = Of(Corners(q, k.b, true)); // the door at its back stands ajar, and later wide open: into it
    CHECK(e.lo.x > -k.w / 2 - .09 && e.hi.x < k.w / 2 + .09 && e.lo.y > -1e-3 && e.hi.y < k.h + .01 && e.lo.z > -k.d / 2 - .12 && e.hi.z < k.d / 2 + .12, "booth %u in age %d: %.3f to %.3f, %.3f to %.3f high, %.3f to %.3f deep", k.look, k.age, e.lo.x, e.hi.x, e.lo.y, e.hi.y, e.lo.z, e.hi.z);
    twice = doubled::Area(q);
    worst = std::max(worst, twice);
    CHECK(twice < .004, "booth %u in age %d: %.4f m2 lie in one place", k.look, k.age, twice);
    CHECK((Glowing(q) > .02) == (k.lit > 0), "booth %u in age %d shines %.3f m2, lit %.0f", k.look, k.age, Glowing(q), k.lit);
    most[1] = std::max(most[1], Triangles(q));
  }
  std::printf("    at most %zu triangles a machine and %zu a booth, %.4f m2 in one place\n", most[0], most[1], worst);
  CHECK(most[0] < 40000 && most[1] < 12000, "%zu, %zu triangles", most[0], most[1]);
}

/** Tills and checkouts: whole, over their own place, the lamp of the lane lit only while the mall is looked after. */
TEST(checkouts_keep_to_their_boxes) {
  Rng r(78);
  size_t most[2] = {0, 0};
  double worst = 0;
  for (int t = 0; t < 48; ++t) {
    Checkout c;
    c.b = Somewhere(r);
    c.age = t % 4;
    c.number = 1 + t % 23;
    c.look = static_cast<uint32_t>(r.Int(1000000));
    Piece p;
    CheckoutLane(p, c);
    PieceIsSound(p, "a checkout");
    CHECK(uvchecks::CoatsUnclear(p) == 0, "a checkout's coat");
    Extent e = Of(Corners(p, c.b, true));
    CHECK(e.lo.x > -c.u - .004 && e.hi.x < c.u + .004 && e.lo.y > -1e-3 && e.hi.y < 2.30 && e.lo.z > -c.v - .004 && e.hi.z < c.v + .004, "checkout %u in age %d: %.3f to %.3f, %.3f to %.3f high, %.3f to %.3f long", c.look, c.age, e.lo.x, e.hi.x, e.lo.y, e.hi.y, e.lo.z, e.hi.z);
    double twice = doubled::Area(p);
    worst = std::max(worst, twice);
    CHECK(twice < .004, "checkout %u in age %d: %.4f m2 lie in one place", c.look, c.age, twice);
    CHECK((Glowing(p) > .15) == (c.age == 0), "checkout %u in age %d shines %.3f m2", c.look, c.age, Glowing(p));
    most[0] = std::max(most[0], Triangles(p));
    Piece q;
    const Base b = Somewhere(r);
    CashRegister(q, b, t % 4);
    PieceIsSound(q, "a till");
    e = Of(Corners(q, b, true));
    CHECK(e.lo.x > -.21 && e.hi.x < .21 && e.lo.y > -1e-3 && e.hi.y < .46 && e.lo.z > -.22 && e.hi.z < .21, "a till in age %d: %.3f to %.3f, %.3f to %.3f high, %.3f to %.3f deep", t % 4, e.lo.x, e.hi.x, e.lo.y, e.hi.y, e.lo.z, e.hi.z);
    twice = doubled::Area(q);
    worst = std::max(worst, twice);
    CHECK(twice < .004, "a till: %.4f m2 lie in one place", twice);
    most[1] = std::max(most[1], Triangles(q));
  }
  std::printf("    at most %zu triangles a checkout and %zu a till, %.4f m2 in one place\n", most[0], most[1], worst);
  CHECK(most[0] < 12000 && most[1] < 2000, "%zu, %zu triangles", most[0], most[1]);
}

/** The wall over an opening and the walls beside it lie in one plane: a step between them shows as a dark line round every doorway. */
static void OpeningsEndAtTheWall(const plan::Plan& m, const char* what) {
  int over = 0, steps = 0;
  for (const plan::Side& s : m.sides) {
    if (s.y0 <= 0 || plan::Length(s.b - s.a) < .5) continue;
    ++over;
    double best = 9, gap = 9;
    for (const plan::Side& t : m.sides) {
      if (t.y0 > 0 || t.shape != s.shape || plan::Dot(t.n, s.n) < .9999) continue;
      const double d = plan::Dot(s.a - t.a, s.n), g = std::min(plan::Length(t.b - s.a), plan::Length(t.a - s.b));
      if (std::fabs(d) > .3 || g > .5 || g > gap + 1e-9) continue;
      best = d; gap = g;
    }
    steps += best < 9 && best > 1e-4;
  }
  CHECK(over > 100 && steps == 0, "%s: %d of %d openings have a wall over them that stands out", what, steps, over);
}
TEST(walls_over_openings_go_on_in_one_plane) {
  const std::function<void(int, const std::function<void(int)>&)> each = [](int n, const std::function<void(int)>& f) { for (int k = 0; k < n; ++k) f(k); };
  for (uint32_t seed : {20190513u, 7u}) {
    auto museumLevel = std::make_unique<museum::Level>();
    CHECK(museum::Build(*museumLevel, seed), "museum %u", seed);
    OpeningsEndAtTheWall(museumLevel->map, "museum");
    auto metroLevel = std::make_unique<metro::Level>();
    CHECK(metro::Build(*metroLevel, seed, each), "station %u", seed);
    for (const metro::Storey& s : metroLevel->storeys) OpeningsEndAtTheWall(s.map, "station");
    auto portLevel = std::make_unique<port::Level>();
    CHECK(port::Build(*portLevel, seed, each), "airport %u", seed);
    for (const port::Storey& s : portLevel->storeys) OpeningsEndAtTheWall(s.map, "airport");
  }
}

int main(int argc, char** argv) { return RunTests(argc, argv, "yr_shape_tests"); }
