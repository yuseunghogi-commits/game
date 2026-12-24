// Checks of the shapes the levels share: what is rounded, moulded, sewn or hung. Each is made by itself, in many sizes, and has
// to be whole from every side. And of the walls over openings, which have to go on in one plane.
#include "PlanMeshChecks.h"

#include "../../Source/YellowRooms/Meshing/Private/Mesh/YRCloth.h"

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

/** Every corner of a piece in the frame it was made in. */
std::vector<V3> Corners(const Piece& p, const Base& b) {
  std::vector<V3> all;
  for (const Buffer& f : p.surf)
    for (size_t k = 0; k < f.Verts(); ++k) {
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
