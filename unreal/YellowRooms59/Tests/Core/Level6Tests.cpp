// Tests for Level 6, Fennel Rise (YRSuburb): the map every plan level must be, its houses, gardens and streets,
// where the signs lead, the two houses that are one house and those that are only alike, and the way out.
#include "PlanChecks.h"

#include "Core/YRSuburb.h"

using namespace planchecks;
using yr::suburb::House;
using yr::suburb::Level;
using yr::suburb::State;
using yr::suburb::Thing;
using yr::suburb::V3;
namespace suburb = yr::suburb;
namespace plan = yr::plan;

/** The game's own estate and another. */
static const std::vector<Level>& Samples() {
  static std::vector<Level> all;
  if (!all.empty()) return all;
  all.resize(2);
  const uint32_t seeds[] = {20190513u, 7u};
  for (size_t k = 0; k < 2; ++k) CHECK(suburb::Build(all[k], seeds[k]), "level, seed %u", seeds[k]);
  return all;
}
static bool Flat(const plan::Prop&) { return false; }
static int KindAt(const Level& l, P2 q) { const int s = l.map.FloorAt(q); return s < 0 ? -1 : l.map.shapes[static_cast<size_t>(s)].kind; }
static const House& Of(const Level& l, int k) { return l.houses[static_cast<size_t>(k)]; }
static Poly Foot(const House& h, double grow = 0) { return plan::Oblong(h.at, h.w + 2 * grow, h.d + 2 * grow, h.turn); }
/** A point in the terms of a house: along its front, and back from its middle. */
static P2 In(const House& h, P2 q) { const P2 e{std::cos(h.turn), std::sin(h.turn)}, d = q - h.at; return {plan::Dot(d, e), plan::Dot(d, plan::Left(e))}; }

TEST(floors_covered_once) { for (const Level& l : Samples()) FloorsOnce(l.map, l.seed); }
TEST(walls_where_floor_ends) { for (const Level& l : Samples()) WallsWhereFloorEnds(l.map, l.seed); }
TEST(folded_passages) { for (const Level& l : Samples()) FoldedPassages(l.map, l.seed, 8, 60); }
TEST(chunks_hold_everything) {
  for (const Level& l : Samples()) {
    ChunksHoldAll(l.map, l.seed, 60, 60);
    size_t n[7] = {};
    for (const suburb::Dressing& d : l.dressing) { n[0] += d.houses.size(); n[1] += d.windows.size(); n[2] += d.openings.size(); n[3] += d.fences.size(); n[4] += d.sheds.size(); n[5] += d.posts.size(); n[6] += d.boxes.size(); }
    CHECK(n[0] == l.houses.size() && n[1] == l.windows.size() && n[2] == l.openings.size() && n[3] == l.fences.size() && n[4] == l.sheds.size() && n[5] == l.posts.size() && n[6] == l.boxes.size(), "each house, window, doorway, fence, shed, sign and box once");
  }
}

TEST(the_estate_is_large_and_varied) {
  for (const Level& l : Samples()) {
    const Plan& m = l.map;
    int kinds[suburb::WayOut + 1] = {}, lines[5] = {}, alone = 0, open = 0, two = 0, garage = 0, twins = 0;
    for (const plan::Shape& s : m.shapes) if (!s.solid) ++kinds[s.kind];
    for (const suburb::Fence& f : l.fences) ++lines[static_cast<int>(f.kind)];
    std::set<int> angles, looks, names;
    for (const House& h : l.houses) {
      angles.insert(static_cast<int>(std::lround(std::remainder(h.turn, 2 * kPi) * 60 / kPi)));
      looks.insert(static_cast<int>(h.look >> 16));
      two += h.storeys == 2;
      if (h.grown >= 0) continue;
      ++alone;
      open += h.open;
      garage += h.garage;
      twins += h.twin >= 0;
    }
    for (const suburb::Street& s : l.streets) names.insert(s.name);
    double road = 0;
    for (const suburb::Street& s : l.streets) for (size_t k = 0; k + 1 < s.line.size(); ++k) road += plan::Length(s.line[k + 1] - s.line[k]);
    int lamps = 0, dark = 0;
    for (const plan::Lamp& p : m.lamps) lamps += p.zone == 1;
    for (const plan::Prop& p : m.props) dark += p.kind == static_cast<int>(Thing::Streetlamp) && !(p.look & 1);
    std::printf("    seed %u: %zu streets (%.1f km), %d houses that stand alone (%d with rooms, %d in pairs, %d garages), %d grown together from %zu, %d of two storeys, %d rooms, %zu doorways and gaps, %zu windows, %zu lengths of fence, %d street lamps burn and %d do not, %zu things, walk %.0f m\n",
                l.seed, l.streets.size(), road / 1000, alone, open, twins, garage, l.grown, l.houses.size() - static_cast<size_t>(alone), two, l.rooms, l.openings.size(), l.windows.size(), l.fences.size(), lamps, dark, m.props.size(), l.walk);
    CHECK(m.w == 700 && m.d == 700 && road > 12000 && alone > 580 && l.grown >= 22 && open > 200 && l.rooms > 2200, "size");
    CHECK(two > 200 && garage > 60 && twins >= 14 && angles.size() > 80 && looks.size() > 500 && names.size() == static_cast<size_t>(suburb::kNames), "%zu angles, %zu looks", angles.size(), looks.size());
    for (int k = 0; k <= suburb::WayOut; ++k) CHECK(kinds[k] > 0, "nothing of kind %d", k);
    for (int k = 0; k < 5; ++k) CHECK(lines[k] > 40, "%d fences of kind %d", lines[k], k);
    CHECK(kinds[suburb::Gap] > 420 && lamps > 120 && dark > 200 && l.swings.size() >= 2 && l.sheds.size() > 70, "%d gaps, %zu playgrounds, %zu sheds", kinds[suburb::Gap], l.swings.size(), l.sheds.size());
    int edge = 0;
    for (const plan::Side& s : m.sides) edge += std::min(std::min(s.a.x, s.b.x), std::min(s.a.z, s.b.z)) < 1.9 || std::max(std::max(s.a.x, s.b.x), std::max(s.a.z, s.b.z)) > 698.1;
    CHECK(edge == 0, "%d walls on the edge of the map", edge);
  }
}

/** Houses are solid where they have no rooms, keep off each other and the streets, and face the ground before them. */
TEST(houses_stand_clear) {
  for (const Level& l : Samples()) {
    int into = 0, road = 0, hollow = 0, shut = 0, plots = 0;
    for (size_t a = 0; a < l.houses.size(); ++a) {
      const House& h = l.houses[a];
      if (h.grown >= 0) continue;
      for (size_t b = 0; b < l.houses.size(); ++b) if (a != b && plan::Length(h.at - l.houses[b].at) < 40) into += plan::Meet(Foot(h, l.houses[b].grown < 0 ? .7 : .2), Foot(l.houses[b]));
      for (P2 q : Foot(h, .4)) { const int k = KindAt(l, q); road += k == suburb::Road || k == suburb::Pave; }
      if (!h.open && static_cast<int>(a) != l.out) for (double u : {-.45, 0.0, .45}) for (double v : {-.45, 0.0, .45}) hollow += l.map.FloorAt(suburb::At(h, u * h.w, v * h.d)) >= 0;
      if (h.open) shut += l.map.FloorAt(suburb::At(h, h.backU, h.d / 2 - .1)) < 0 && l.map.FloorAt(suburb::At(h, h.doorU, -h.d / 2 + .1)) < 0;
      plots += h.plot.size() < 3 || plan::Area(h.plot) < h.w * h.d;
      for (P2 q : Foot(h, -.05)) plots += !h.plot.empty() && !plan::Inside(h.plot, q);
    }
    CHECK(into == 0 && road == 0, "seed %u: %d houses too close, %d corners in a street", l.seed, into, road);
    CHECK(hollow == 0 && shut == 0 && plots == 0, "seed %u: %d hollow, %d with rooms but no door, %d gardens do not hold their house", l.seed, hollow, shut, plots);
  }
}

/** Fences and sheds are solid from end to end, and nothing solid stands on open ground but them, houses and hedges. */
TEST(what_is_solid_outside) {
  for (const Level& l : Samples()) {
    const Plan& m = l.map;
    int open = 0, stray = 0, n = 0;
    for (const suburb::Fence& f : l.fences) for (double t : {.03, .5, .97}) open += m.FloorAt(f.a + (f.b - f.a) * t) >= 0;
    for (const suburb::Shed& s : l.sheds) open += m.FloorAt(s.at) >= 0;
    CHECK(open == 0, "seed %u: %d open places in fences and sheds", l.seed, open);
    std::vector<std::vector<int>> bins(70 * 70);
    const auto Bin = [&](P2 q) { return static_cast<size_t>(std::min(69, std::max(0, static_cast<int>(q.z / 10)))) * 70 + static_cast<size_t>(std::min(69, std::max(0, static_cast<int>(q.x / 10)))); };
    for (size_t k = 0; k < l.fences.size(); ++k) { const suburb::Fence& f = l.fences[k]; const double w = plan::Length(f.b - f.a); std::set<size_t> in; for (double t = 0; t <= w; t += 2) in.insert(Bin(f.a + (f.b - f.a) * (t / w))); in.insert(Bin(f.b)); for (size_t b : in) bins[b].push_back(static_cast<int>(k)); }
    for (const plan::Side& s : m.sides) {
      const P2 q = (s.a + s.b) * .5 + s.n * .02, back = (s.a + s.b) * .5 - s.n * .02;
      const int kind = KindAt(l, q);
      if (kind < 0 || !suburb::Outdoors(kind) || m.FloorAt(back) >= 0 || plan::Length(s.b - s.a) < .1) continue;
      ++n;
      bool held = q.x < 2.1 || q.z < 2.1 || q.x > 697.9 || q.z > 697.9;
      for (const House& h : l.houses) held = held || (std::abs(h.at.x - q.x) < 13 && std::abs(h.at.z - q.z) < 13 && plan::Inside(Foot(h, .02), back));
      for (const suburb::Shed& h : l.sheds) held = held || (std::abs(h.at.x - q.x) < 3 && std::abs(h.at.z - q.z) < 3 && plan::Inside(plan::Oblong(h.at, h.w + .04, h.d + .04, h.turn), back));
      const size_t b = Bin(back);
      for (int dz = -1; dz <= 1 && !held; ++dz) for (int dx = -1; dx <= 1 && !held; ++dx) {
        const long o = static_cast<long>(b) + dz * 70 + dx;
        if (o < 0 || o >= 4900) continue;
        for (int k : bins[static_cast<size_t>(o)]) { const suburb::Fence& f = l.fences[static_cast<size_t>(k)]; held = held || plan::Inside(plan::Strip(f.a, f.b, f.thick + .04, f.thick / 2 + .04), back); }
      }
      if (!held && ++stray <= 4) std::printf("      nothing is drawn at %.2f %.2f, %.2f m of wall\n", back.x, back.z, plan::Length(s.b - s.a));
    }
    CHECK(stray <= n / 250, "seed %u: %d of %d walls outside belong to nothing", l.seed, stray, n);
  }
}

TEST(it_can_be_walked) {
  for (const Level& l : Samples()) {
    const House &in = Of(l, l.in), &out = Of(l, l.out);
    std::vector<P2> places{suburb::At(in, in.doorU, -in.d / 2 - .9), suburb::At(out, out.doorU, -out.d / 2 - .9), suburb::At(in, in.backU, in.d / 2 + .8), suburb::At(in, in.doorU, -in.d / 2 + 1)};
    for (P2 q : l.swings) places.push_back(q + P2{0, .8});
    CanBeWalked(l.map, l.seed, Flat, {l.start.x, l.start.z}, {l.door.x, l.door.z}, l.door.turn, 2.4, places, l.openings);
  }
}
/** The hall of the open one is reached although its front door is shut, and only by its back door. */
TEST(round_the_back) {
  for (const Level& l : Samples()) {
    const House& in = Of(l, l.in);
    const P2 e{std::cos(l.latch.turn), std::sin(l.latch.turn)}, front{l.latch.x, l.latch.z}, back = suburb::At(in, in.backU, in.d / 2), hall = suburb::At(in, in.doorU, -in.d / 2 + 1);
    for (int both : {0, 1}) {
      Walk w(l.map, Flat);
      w.Block(plan::Strip(front - e * .1, front + e * .3, 1.6));
      if (both) w.Block(plan::Strip(back - e * .1, back + e * .3, 1.8));
      w.From({l.start.x, l.start.z});
      CHECK(w.Reached(front - e * .8, .3), "seed %u: the step", l.seed);
      for (int h : {l.in, l.out}) CHECK(w.Reached(l.boxes[static_cast<size_t>(l.boxOf[static_cast<size_t>(h)])].at, .8), "seed %u: a letter box", l.seed);
      CHECK(w.Reached(hall, .3) == !both, "seed %u: the hall with the front door shut%s", l.seed, both ? " and the back door too" : "");
    }
  }
}
TEST(doorways_join_two_rooms) { for (const Level& l : Samples()) DoorwaysJoin(l.map, l.seed, l.openings, .94); }

TEST(things_stand_clear) {
  for (const Level& l : Samples()) {
    const std::vector<int> kinds = StandsClear(l.map, l.seed, Flat, static_cast<int>(Thing::Basket) + 1);
    for (size_t k = 0; k < kinds.size(); ++k) CHECK(kinds[k] > 0, "none of thing %zu", k);
    std::vector<int> bins(49, 0);
    for (const plan::Prop& p : l.map.props) ++bins[static_cast<size_t>(std::min(6, static_cast<int>(p.x / 100)) + 7 * std::min(6, static_cast<int>(p.z / 100)))];
    for (int b : bins) CHECK(b > 90, "seed %u: a part of the estate with only %d things", l.seed, b);
    int out = 0, in = 0;
    for (const plan::Prop& p : l.map.props) {
      const bool outside = suburb::Outdoors(l.map.shapes[static_cast<size_t>(p.shape)].kind), ofGarden = p.kind <= static_cast<int>(Thing::GardenChair) || p.kind == static_cast<int>(Thing::Rail) || p.kind == static_cast<int>(Thing::Pole);
      (ofGarden ? out : in) += p.kind != static_cast<int>(Thing::Tree) && outside != ofGarden;
    }
    CHECK(out == 0 && in == 0, "seed %u: %d garden things inside, %d of the house outside", l.seed, out, in);
  }
}

/** Windows lie on an outer wall, clear of doorways, with a room or nothing behind them. */
TEST(windows) {
  for (const Level& l : Samples()) {
    int off = 0, door = 0, lit = 0;
    for (const suburb::Window& w : l.windows) {
      const House& h = Of(l, w.house);
      const P2 e = plan::Left(w.n), q = In(h, w.at);
      lit += w.lit;
      off += std::min(std::abs(std::abs(q.x) - h.w / 2), std::abs(std::abs(q.z) - h.d / 2)) > 1e-6 || w.y - w.h / 2 < .7 || w.y + w.h / 2 > suburb::EavesOf(h);
      for (double s : {-.5, 0.0, .5}) {
        const P2 at = w.at + e * (s * w.w);
        off += !suburb::Outdoors(KindAt(l, at + w.n * .1)) && KindAt(l, at + w.n * .1) >= 0;
        if (w.y < 2.5) door += l.map.FloorAt(at - w.n * .05) >= 0;
      }
      if (w.y < 2.5) for (double u : {h.doorU, h.backU}) for (int f : {0, 1}) if (u == (f ? h.backU : h.doorU) && plan::Dot(suburb::Normal(h, static_cast<suburb::Face>(f)), w.n) > .99 && h.grown < 0) door += std::abs(q.x - u) < w.w / 2 + .5;
    }
    std::printf("    seed %u: %zu windows, light in %d\n", l.seed, l.windows.size(), lit);
    CHECK(off == 0 && door == 0, "seed %u: %d windows off their wall, %d over a doorway", l.seed, off, door);
    CHECK(lit > 500 && lit < static_cast<int>(l.windows.size()) / 3, "%d lit", lit);
  }
}

/** All one sees of a house, in its own terms. */
static std::multiset<std::string> Seen(const Level& l, int k, bool things) {
  const House& h = Of(l, k);
  std::multiset<std::string> all;
  char t[160];
  const auto Cm = [](double x) { return static_cast<long>(std::lround(x * 50 + .137)) * 2; };
  std::snprintf(t, sizeof t, "house %.3f %.3f %u %d %d %d %d", h.w, h.d, h.look, h.storeys, h.porch, h.chimney, h.garage);
  all.insert(t);
  for (const suburb::Window& w : l.windows) if (w.house == k) { const P2 q = In(h, w.at); std::snprintf(t, sizeof t, "window %ld %ld %.2f %.2f %.2f %d %d", Cm(q.x), Cm(q.z), w.y, w.w, w.h, w.look, w.lit); all.insert(t); }
  const suburb::Letterbox& b = l.boxes[static_cast<size_t>(l.boxOf[static_cast<size_t>(k)])];
  std::snprintf(t, sizeof t, "box %.1f", In(h, b.at).x);
  all.insert(t);
  if (things) for (const plan::Prop& p : l.map.props) if (p.kind == static_cast<int>(Thing::Bin) || p.kind == static_cast<int>(Thing::Car) || p.kind == static_cast<int>(Thing::Porchpost) || p.kind == static_cast<int>(Thing::Rail) || p.kind == static_cast<int>(Thing::Bush)) { const P2 q = In(h, {p.x, p.z}); if (std::abs(q.x) < h.w / 2 + .5 && q.z > -h.d / 2 - 1.7 && q.z < 0) { std::snprintf(t, sizeof t, "thing %d %ld %ld", p.kind, Cm(q.x), Cm(q.z)); all.insert(t); } }
  return all;
}

TEST(no_wardrobe_before_a_window) {
  for (const Level& l : Samples()) {
    int covered = 0, all = 0;
    for (const suburb::Window& w : l.windows) {
      if (w.y > 2.5) continue; // upstairs is nothing but windows
      ++all;
      covered += Before(l.map, w.at - w.n * .25, w.n * -1, w.w / 2 - .02, [](const plan::Prop& p) {
        const suburb::Thing t = static_cast<suburb::Thing>(p.kind);
        return t == suburb::Thing::Floorlamp || t == suburb::Thing::Tv ? 0 : t == suburb::Thing::Dresser ? p.h + .8 : p.h;
      }) > w.y - w.h / 2 + .1;
    }
    CHECK(all > 3000 && covered < all / 300, "seed %u: something tall stands before %d of %d windows", l.seed, covered, all);
  }
}

TEST(the_pair_and_those_only_alike) {
  for (const Level& l : Samples()) {
    const House &a = Of(l, l.in), &b = Of(l, l.out);
    CHECK(a.twin == l.out && b.twin == l.in && a.number == b.number && !a.differs && !b.differs && a.open && !b.open, "seed %u", l.seed);
    CHECK(Seen(l, l.in, true) == Seen(l, l.out, true), "seed %u: the two differ", l.seed);
    if (Seen(l, l.in, true) != Seen(l, l.out, true)) { for (const std::string& s : Seen(l, l.in, true)) if (!Seen(l, l.out, true).count(s)) std::printf("      in  %s\n", s.c_str()); for (const std::string& s : Seen(l, l.out, true)) if (!Seen(l, l.in, true).count(s)) std::printf("      out %s\n", s.c_str()); }
    CHECK(std::abs(std::remainder(a.turn - b.turn, 2 * kPi)) < 1e-9 && std::abs(In(a, b.at).z) < 1e-6 && plan::Length(a.at - b.at) < 18, "side by side");
    int pairs = 0;
    std::set<int> how;
    for (size_t k = 0; k < l.houses.size(); ++k) {
      const House& h = l.houses[k];
      if (h.twin < static_cast<int>(k) || static_cast<int>(k) == l.in || static_cast<int>(k) == l.out) continue;
      const House& o = Of(l, h.twin);
      ++pairs;
      CHECK((h.differs == 0) != (o.differs == 0) && h.number != o.number && !h.open && !o.open && h.look == o.look, "seed %u: a false pair has one thing that differs", l.seed);
      const int d = h.differs + o.differs;
      how.insert(d);
      std::multiset<std::string> x = Seen(l, static_cast<int>(k), false), y = Seen(l, h.twin, false);
      if (d == 1) CHECK(x.size() != y.size(), "a window more");
      else if (d == 4) CHECK(x.size() == y.size() && x != y, "a window lit");
      else { CHECK(x == y, "all else is the same"); for (const std::string& s : x) if (!y.count(s)) std::printf("      %zu %s\n", k, s.c_str()); }
    }
    CHECK(pairs >= 6 && how.size() >= 4, "seed %u: %d pairs only alike, %zu ways", l.seed, pairs, how.size());
  }
}

/** The way to the pair (cm) from everywhere, on squares of half a metre, straight and slanting. */
struct Steps {
  int nx, nz;
  std::vector<int> d;
  Steps(const Level& l, P2 to) {
    const Walk w(l.map, Flat);
    nx = w.nx / 5;
    nz = w.nz / 5;
    d.assign(static_cast<size_t>(nx) * nz, -1);
    std::vector<uint8_t> can(d.size(), 0);
    for (int j = 0; j < nz; ++j) for (int i = 0; i < nx; ++i) can[static_cast<size_t>(j * nx + i)] = w.can[static_cast<size_t>(j * 5 + 2) * static_cast<size_t>(w.nx) + static_cast<size_t>(i * 5 + 2)];
    std::priority_queue<std::pair<int, int>, std::vector<std::pair<int, int>>, std::greater<std::pair<int, int>>> q;
    q.push({0, At(to, can)});
    d[static_cast<size_t>(q.top().second)] = 0;
    while (!q.empty()) {
      const auto [cm, c] = q.top();
      q.pop();
      if (d[static_cast<size_t>(c)] != cm) continue;
      for (int v = -1; v <= 1; ++v) for (int u = -1; u <= 1; ++u) {
        const int o = c + v * nx + u;
        if ((!u && !v) || o < 0 || o >= nx * nz || !can[static_cast<size_t>(o)] || (u && v && !(can[static_cast<size_t>(c + u)] && can[static_cast<size_t>(c + v * nx)]))) continue;
        const int then = cm + (u && v ? 71 : 50);
        if (d[static_cast<size_t>(o)] >= 0 && d[static_cast<size_t>(o)] <= then) continue;
        d[static_cast<size_t>(o)] = then;
        q.push({then, o});
      }
    }
  }
  int At(P2 p, const std::vector<uint8_t>& can) const {
    int best = 0, least = 1 << 30;
    for (int v = -3; v <= 3; ++v) for (int u = -3; u <= 3; ++u) { const int c = (static_cast<int>(p.z / .5) + v) * nx + static_cast<int>(p.x / .5) + u; if (c >= 0 && c < nx * nz && can[static_cast<size_t>(c)] && u * u + v * v < least) { least = u * u + v * v; best = c; } }
    return best;
  }
  /** The shortest way within 1.5 m of a point, a large number for none. */
  int Near(P2 p) const {
    int best = 1 << 20;
    for (int v = -3; v <= 3; ++v) for (int u = -3; u <= 3; ++u) { const int i = static_cast<int>(p.x / .5) + u, j = static_cast<int>(p.z / .5) + v; if (i >= 0 && j >= 0 && i < nx && j < nz && d[static_cast<size_t>(j * nx + i)] >= 0) best = std::min(best, d[static_cast<size_t>(j * nx + i)]); }
    return best;
  }
};

/** An arrow points the way one has to walk, and one meets them all along that way. */
TEST(where_the_signs_lead) {
  for (const Level& l : Samples()) {
    const House &a = Of(l, l.in), &b = Of(l, l.out);
    const P2 before = (a.at + b.at) * .5 + suburb::Normal(a, suburb::Front) * (a.d / 2 + 3);
    const Steps go(l, before);
    int twins = 0, wrong = 0, swings = 0, street = 0;
    std::vector<P2> signs;
    for (const suburb::Post& p : l.posts) {
      CHECK(!p.boards.empty() && p.boards.size() <= 3 && KindAt(l, p.at) == suburb::Pave, "a sign with boards on a pavement");
      for (const suburb::Board& o : p.boards) {
        swings += o.what == suburb::Shows::Swings;
        street += o.what == suburb::Shows::Street;
        if (o.what != suburb::Shows::Twins) continue;
        ++twins;
        signs.push_back(p.at);
        const P2 way{std::cos(o.turn), std::sin(o.turn)};
        wrong += std::min(go.Near(p.at + way * 6), go.Near(p.at + way * 9)) + 150 > go.Near(p.at);
      }
    }
    CHECK(twins > 120 && swings > 25 && street > 60, "seed %u: %d signs with two houses, %d with swings, %d with a name", l.seed, twins, swings, street);
    CHECK(wrong <= twins / 25, "seed %u: %d of %d arrows lead away", l.seed, wrong, twins);
    // along the way from the start: how far one ever walks without a sign in view
    P2 q{l.start.x, l.start.z};
    int c = static_cast<int>(q.z / .5) * go.nx + static_cast<int>(q.x / .5);
    double gone = 0, last = 0, most = 0, all = go.Near(q) * .01;
    bool first = false;
    for (P2 s : signs) first = first || (plan::Length(s - q) < 14 && l.map.Sees(q, s) && plan::Dot(plan::Unit(s - q), plan::Facing(l.start.yaw)) > .6);
    while (go.d[static_cast<size_t>(c)] > 0) {
      int next = c;
      for (int v = -1; v <= 1; ++v) for (int u = -1; u <= 1; ++u) { const int o = c + v * go.nx + u; if (go.d[static_cast<size_t>(o)] >= 0 && go.d[static_cast<size_t>(o)] < go.d[static_cast<size_t>(next)]) next = o; }
      gone += (go.d[static_cast<size_t>(c)] - go.d[static_cast<size_t>(next)]) * .01;
      c = next;
      q = {(c % go.nx + .5) * .5, (static_cast<double>(c / go.nx) + .5) * .5};
      for (P2 s : signs) if (plan::Length(s - q) < 16 && l.map.Sees(q, s)) { most = std::max(most, gone - last); last = gone; break; }
    }
    std::printf("    seed %u: %zu signs, %d of them show the two houses; %.0f m along paths, never more than %.0f m without one in view\n", l.seed, l.posts.size(), twins, all, most);
    CHECK(first && most < 130, "seed %u: %.0f m without a sign, the first %s", l.seed, most, first ? "in view" : "not in view");
    CHECK(l.walk > 220 && l.walk < 540, "seed %u: %.0f m", l.seed, l.walk);
  }
}

TEST(the_letter_boxes) {
  for (const Level& l : Samples()) {
    CHECK(l.boxes.size() > 560, "%zu boxes", l.boxes.size());
    int missed = 0, far = 0;
    for (size_t k = 0; k < l.boxes.size(); ++k) {
      const suburb::Letterbox& b = l.boxes[k];
      CHECK(l.boxOf[static_cast<size_t>(b.house)] == static_cast<int>(k), "whose box");
      far += plan::Length(b.at - suburb::At(Of(l, b.house), Of(l, b.house).doorU, -Of(l, b.house).d / 2)) > 9.5;
      const V3 at = suburb::PlaceOf(l, static_cast<int>(k));
      for (double a : {.3, 2.4, 4.4}) {
        const P2 eye = b.at + P2{std::cos(a), std::sin(a)} * 1.1;
        const double d = std::sqrt(1.1 * 1.1 + (1.45 - at.y) * (1.45 - at.y));
        missed += suburb::AimedAt(l, {eye.x, 1.45, eye.z}, {(at.x - eye.x) / d, (at.y - 1.45) / d, (at.z - eye.z) / d}) != static_cast<int>(k);
      }
    }
    CHECK(missed == 0 && far == 0, "seed %u: %d looks miss their box, %d stand far from their house", l.seed, missed, far);
    CHECK(suburb::AimedAt(l, {l.start.x, 1.45, l.start.z}, {0, 1, 0}) < 0, "none in the sky");
    // one flag of the pair takes the other along; no other flag does
    State s;
    int along = 0;
    for (size_t k = 0; k < l.boxes.size(); ++k) {
      suburb::Turn(l, s, static_cast<int>(k));
      int up = 0;
      for (uint8_t u : s.up) up += u;
      const bool pair = l.boxes[k].house == l.in || l.boxes[k].house == l.out;
      CHECK(up == (pair ? 2 : 1) && s.up[k], "seed %u: box %zu lifts %d flags", l.seed, k, up);
      along += up == 2;
      suburb::Turn(l, s, static_cast<int>(k));
      for (uint8_t u : s.up) CHECK(!u, "down again");
    }
    CHECK(along == 2, "%d", along);
  }
}

TEST(the_front_doors) {
  for (const Level& l : Samples()) {
    const auto Look = [](P2 from, P2 to) { const double d = std::hypot(to.x - from.x, to.z - from.z, .3); return V3{(to.x - from.x) / d, -.3 / d, (to.z - from.z) / d}; };
    int missed = 0, open = 0;
    for (size_t k = 0; k < l.houses.size(); ++k) {
      const House& h = l.houses[k];
      if (h.grown >= 0) continue;
      const P2 door = suburb::At(h, h.doorU, -h.d / 2), at = door + suburb::Normal(h, suburb::Front) * 1.2;
      const int hit = suburb::DoorAimedAt(l, {at.x, 1.45, at.z}, Look(at, door));
      if (h.open && static_cast<int>(k) != l.in) open += hit == static_cast<int>(k); else missed += hit != static_cast<int>(k);
      const P2 behind = door - suburb::Normal(h, suburb::Front) * 1.2;
      missed += suburb::DoorAimedAt(l, {behind.x, 1.45, behind.z}, Look(behind, door)) == static_cast<int>(k);
    }
    CHECK(missed == 0 && open == 0, "seed %u: %d looks miss a door, %d open doors can be knocked on", l.seed, missed, open);
    const P2 in{std::cos(l.latch.turn), std::sin(l.latch.turn)}, q{l.latch.x, l.latch.z}, hall = q + in * 1.4, step = q - in * 1.2;
    CHECK(suburb::LatchAimedAt(l, {hall.x, 1.45, hall.z}, Look(hall, q)) && !suburb::LatchAimedAt(l, {step.x, 1.45, step.z}, Look(step, q)) && !suburb::LatchAimedAt(l, {hall.x, 1.45, hall.z}, Look(q, hall)), "seed %u: the latch is on the inside", l.seed);
  }
}

TEST(the_way_out) {
  for (const Level& l : Samples()) {
    const Plan& m = l.map;
    const P2 in{std::cos(l.door.turn), std::sin(l.door.turn)}, door{l.door.x, l.door.z};
    CHECK(m.FloorAt(door + in * .2) >= 0 && m.FloorAt(door + in * 6.2) >= 0 && m.FloorAt(door + in * 7) < 0 && KindAt(l, door + in * 3) == suburb::WayOut, "a way behind the door that ends");
    int ways = 0;
    for (const suburb::Opening& o : l.openings) ways += o.from == suburb::WayOut || o.to == suburb::WayOut || KindAt(l, o.b + o.n * .2) == suburb::WayOut;
    CHECK(ways == 1, "seed %u: %d ways in", l.seed, ways);
    const auto Past = [&](double t) { return suburb::PastDoor(l, (door + in * t).x, (door + in * t).z); };
    CHECK(!Past(-.5) && !Past(1.0) && Past(2.6) && Past(4.5) && !suburb::PastDoor(l, l.start.x, l.start.z), "it counts from well inside");
    CHECK(m.Clear(door + in * 2, 1) > .5 && m.Clear({l.start.x, l.start.z}, 1.2) > 1, "a person fits");
  }
}

TEST(what_lamps_light) {
  Plan m = Samples()[0].map;
  WhatLampsLight(m, 14, 45, 60);
}

TEST(the_same_every_time) {
  Level again;
  const Level& l = Samples()[0];
  const auto t1 = std::chrono::steady_clock::now();
  CHECK(suburb::Build(again, l.seed), "again");
  const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t1).count();
  bool same = again.map.sides.size() == l.map.sides.size() && again.map.lamps.size() == l.map.lamps.size() && again.windows.size() == l.windows.size() && again.map.props.size() == l.map.props.size() && again.fences.size() == l.fences.size() && again.in == l.in;
  for (size_t k = 0; same && k < l.map.props.size(); ++k) same = again.map.props[k].x == l.map.props[k].x && again.map.props[k].turn == l.map.props[k].turn;
  CHECK(same && suburb::Print(again) == suburb::Print(l) && suburb::Print(l) != suburb::Print(Samples()[1]), "two builds of one seed differ");
  std::printf("    %.2f s\n", s);
  CHECK(s < 40, "%.1f s", s);
}

TEST(other_seeds) { for (uint32_t seed : {1u, 2u, 99u}) { Level l; CHECK(suburb::Build(l, seed), "seed %u", seed); } }
TEST(more_seeds) { for (uint32_t seed : {1234567u, 31u, 4242u}) { Level l; CHECK(suburb::Build(l, seed), "seed %u", seed); } }

int main(int argc, char** argv) { return RunTests(argc, argv, "yr_level6_tests"); }
