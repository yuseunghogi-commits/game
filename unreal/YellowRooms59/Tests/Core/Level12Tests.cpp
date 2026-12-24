// Tests for Level 12 (YRMuseum, YRMuseumMesh, the stage that runs it): the museum on foot, rooms that only their pictures
// lead to, what hangs where and that it can never shut anybody in, the canvas, and the whole way out through it.
#include "StageChecks.h"

#include "Core/YRMetro.h"
#include "Core/YRMuseum.h"
#include "Mesh/YRMuseumMesh.h"

using namespace yr;
using namespace yr::museum;
using namespace stagechecks;
using planchecks::OpenPoint;

namespace {
constexpr double kPi = 3.14159265358979323846;
const uint32_t kSeeds[] = {20190513u, 7u, 11u, 2024u};
const std::vector<Level>& Samples() {
  static std::vector<Level> all;
  if (!all.empty()) return all;
  all.resize(4);
  OnThreads(4, [&](int k) { all[static_cast<size_t>(k)].seed = Build(all[static_cast<size_t>(k)], kSeeds[k]) ? kSeeds[k] : 0; });
  for (size_t k = 0; k < 4; ++k) CHECK(all[k].seed == kSeeds[k], "level, seed %u", kSeeds[k]);
  return all;
}
const Room& RoomOf(const Level& l, int k) { return l.rooms[static_cast<size_t>(k)]; }
const Hook& HookOf(const Level& l, int k) { return l.hooks[static_cast<size_t>(k)]; }
bool Shut_(const Level& l, int room) { return room >= 0 && RoomOf(l, room).kind == Shut; }
V3 Eye(P2 q) { return {q.x, kEye, q.z}; }
/** The rooms one can get to by pictures: from where one walks (kNoRoom stands for all of that), or from a shut room. */
std::set<int> Reached(const Level& l, const Hung& h, int from) {
  const auto part = [&](int room) { return room == kYardRoom ? kYardRoom : Shut_(l, room) ? room : kNoRoom; };
  std::set<int> in{part(from)};
  for (bool more = true; more;) {
    more = false;
    for (size_t k = 0; k < l.hooks.size(); ++k) if (h.on[k] >= 0 && !h.Blank(l, h.on[k]) && in.count(part(l.hooks[k].room))) more = in.insert(part(h.ViewOf(l, h.on[k]).room)).second || more;
  }
  return in;
}
} // namespace

// ------------------------------------------------------------------------------------------------ the map
TEST(a_museum_of_two_hundred_rooms_and_more) {
  std::set<uint64_t> prints;
  for (const Level& l : Samples()) {
    double ways = 0, floor = 0;
    int kinds[Kinds] = {}, down = 0, murals = 0;
    for (const Walk& w : l.ways) ways += plan::Length(w.b - w.a);
    for (const Room& o : l.rooms) { ++kinds[o.kind]; floor += o.w * o.d; }
    for (const Picture& p : l.pictures) ++(p.mural ? murals : down);
    std::printf("    seed %u: %.1f km of passages, %zu rooms of %.0f m2 together: %d galleries, %d cabinets, %d halls, %d long, %d round, %d with sculpture, %d with cases, %d shut; %zu hooks, %d pictures, %d murals; %.0f m to the glass\n",
                l.seed, ways / 1000, l.rooms.size(), floor, kinds[Gallery], kinds[Cabinet], kinds[Hall], kinds[Long], kinds[museum::Round], kinds[Casts], kinds[Cases], kinds[Shut], l.hooks.size(), down, murals, l.walk);
    CHECK(l.rooms.size() > 200 && floor > 22000 && ways > 2000, "how large it is");
    CHECK(kinds[Hall] > 4 && kinds[Long] > 4 && kinds[museum::Round] > 0 && kinds[Casts] > 4 && kinds[Cases] > 2 && kinds[Shut] == 14 && kinds[Glass] == 2 && kinds[Start] == 1, "rooms of every kind");
    CHECK(down > 80 && murals > 20 && l.hooks.size() > l.pictures.size() + 100 && l.walk > 100, "pictures, and hooks that have none");
    planchecks::FloorsOnce(l.map, l.seed);
    planchecks::WallsWhereFloorEnds(l.map, l.seed);
    planchecks::StandsClear(l.map, l.seed, [](const plan::Prop& p) { return p.kind == Tree; }, ThingsEnd);
    prints.insert(PrintOf(l));
  }
  CHECK(prints.size() == Samples().size(), "every number has its own map");
  Level again;
  CHECK(Build(again, 7) && PrintOf(again) == PrintOf(Samples()[1]), "the same number the same one");
  int all = 0;
  std::atomic<int> good{0};
  OnThreads(16, [&](int k) { Level l; good += Build(l, 100 + static_cast<uint32_t>(k)); });
  all = good;
  CHECK(all == 16, "any number has one (%d of 16)", all);
}

TEST(one_maze_on_foot_and_rooms_apart_from_it) {
  const std::vector<Level>& all = Samples();
  std::vector<std::string> said(4);
  std::vector<int> bad(4, 0);
  OnThreads(4, [&](int i) {
    const Level& l = all[static_cast<size_t>(i)];
    planchecks::Walk w(l.map, [](const plan::Prop& p) { return p.kind == Tree; });
    w.From(l.start.At(7.4, 0));
    int cut = 0, in = 0, blind = 0, off = 0;
    for (const Room& o : l.rooms) { if (o.kind == Shut) in += w.Reached(o.at, 1.5); else cut += !w.Reached(o.at, std::max(o.w, o.d) / 2); }
    for (const Hook& h : l.hooks) if (!Shut_(l, h.room)) cut += !w.Reached(h.at + h.n * 1.1, .3);
    in += w.Reached(l.yard.At(0, 0), 8);
    // places with one way on only
    for (const Room& o : l.rooms) blind += o.wing >= 0 && o.kind != Shut && o.doors < 2;
    // where a picture puts one there is room to stand, and one gets on from there
    for (const Picture& p : l.pictures) { if (p.view.room < 0) continue; off += !w.can[static_cast<size_t>(w.At(p.view.at))] || RoomAt(l, p.view.at) != p.view.room; if (!Shut_(l, p.view.room)) off += !w.Reached(p.view.at, .2); }
    char b[200];
    std::snprintf(b, sizeof b, "    seed %u: %.1f %% of all floor on foot; %d places cut off, %d shut rooms open, %d of %zu rooms with one doorway, %d pictures lead nowhere", l.seed, 100 * w.Share(), cut, in, blind, l.rooms.size(), off);
    said[static_cast<size_t>(i)] = b;
    bad[static_cast<size_t>(i)] = cut + in + off + (blind > 24);
  });
  for (size_t k = 0; k < 4; ++k) { std::printf("%s\n", said[k].c_str()); CHECK(bad[k] == 0, "%s", said[k].c_str()); }
}

// ------------------------------------------------------------------------------------------------ pictures
TEST(every_shut_room_has_its_picture_and_a_way_back) {
  for (const Level& l : Samples()) {
    Hung h;
    h.Restart(l);
    const std::set<int> in = Reached(l, h, kNoRoom);
    CHECK(in.size() == 15, "seed %u: %zu of 14 shut rooms are to be reached", l.seed, in.size() - 1);
    for (int k : l.shut) {
      int own = 0, out = 0;
      for (const Picture& p : l.pictures) { own += p.view.room == k; out += p.mural && HookOf(l, p.home).room == k && !Shut_(l, p.view.room); }
      CHECK(own == 1 && out == 1, "seed %u: room %d: %d pictures of it, %d murals out", l.seed, k, own, out);
    }
    // the canvas is in the second, whose picture is in the first, whose picture is where one walks
    const auto of = [&](int room) { for (const Picture& p : l.pictures) if (p.view.room == room) return HookOf(l, p.home).room; return -9; };
    CHECK(HookOf(l, l.pictures.back().home).room == l.shut[1] && of(l.shut[1]) == l.shut[0] && of(l.shut[0]) >= 0 && !Shut_(l, of(l.shut[0])), "seed %u: where the canvas is", l.seed);
    // no picture shows the yard's inside, and none is hung twice
    std::set<int> homes;
    for (const Picture& p : l.pictures) { CHECK(p.view.room != kYardRoom, "none of the yard"); CHECK(homes.insert(p.home).second, "one on each hook"); }
    CHECK(!in.count(kYardRoom), "the yard is not to be reached");
  }
}

TEST(nobody_can_shut_himself_in) {
  // anybody, doing anything, for a long time: from where they are they can get to every shut room, or have its picture in hand
  for (const Level& l : Samples()) {
    Rng r(l.seed);
    Hung h;
    h.Restart(l);
    int room = kNoRoom, worst = 0, yard = 0;
    for (int t = 0; t < 6000; ++t) {
      // the hooks where one is now
      std::vector<int> here, ways;
      for (size_t k = 0; k < l.hooks.size(); ++k) if ((Shut_(l, room) ? l.hooks[k].room == room : !Shut_(l, l.hooks[k].room))) { if (!l.hooks[k].mural) here.push_back(static_cast<int>(k)); if (h.on[k] >= 0 && !h.Blank(l, h.on[k])) ways.push_back(static_cast<int>(k)); }
      if (r.Chance(.5) || ways.empty()) h.Use(l, here[static_cast<size_t>(r.Int(static_cast<int>(here.size())))]);
      else {
        // gladly into a shut room
        int k = ways[static_cast<size_t>(r.Int(static_cast<int>(ways.size())))];
        for (int q : ways) if (Shut_(l, h.ViewOf(l, h.on[static_cast<size_t>(q)]).room) && r.Chance(.3)) k = q;
        const int to = h.ViewOf(l, h.on[static_cast<size_t>(k)]).room;
        if (to == kYardRoom) { ++yard; continue; }
        room = Shut_(l, to) ? to : kNoRoom;
      }
      for (double s = 0; s < 6; s += .5) h.Step(l, .5, false);
      if (t % 5) continue;
      std::set<int> in = Reached(l, h, room);
      if (h.hand >= 0 && !h.Blank(l, h.hand)) { const int to = h.ViewOf(l, h.hand).room; if (Shut_(l, to)) { in.insert(to); const std::set<int> more = Reached(l, h, to); in.insert(more.begin(), more.end()); } }
      if (!in.count(kNoRoom)) worst = 99;
      for (int k : l.shut) if (!in.count(k)) ++worst;
      if (worst) break;
    }
    CHECK(worst == 0, "seed %u: %d rooms were lost", l.seed, worst);
    std::printf("    seed %u: 6000 things done at random, no room lost; the canvas showed the yard %d times\n", l.seed, yard);
  }
}

TEST(a_picture_fits_the_room_it_shows) {
  // going through, one stands and looks as if the wall had not been there
  for (const Level& l : Samples()) {
    Hung h;
    h.Restart(l);
    Rng r(4);
    int through = 0;
    for (size_t k = 0; k < l.hooks.size(); ++k) {
      if (h.on[k] < 0 || h.Blank(l, h.on[k])) continue;
      const Hook& o = l.hooks[k];
      const Size& z = SizeOf(o.mural);
      const double s = z.Near() - .02, a = r.Range(-.3, .3) * z.w;
      const P2 right = plan::Left(o.n * -1), q = o.at + o.n * (s + kDeep) + right * a;
      const V3 in{-o.n.x, 0, -o.n.z};
      P2 to;
      double turn = 0;
      const int hook = h.Enter(l, Eye(q), in, in, &to, &turn);
      if (hook != static_cast<int>(k)) { CHECK(false, "seed %u: hook %zu lets nobody through", l.seed, k); continue; }
      ++through;
      const View& v = h.ViewOf(l, h.on[k]);
      const P2 f = plan::Facing(v.yaw);
      CHECK(std::fabs(Dot(to - v.at, f) - .02) < 1e-9 && std::fabs(Dot(to - v.at, plan::Left(f)) - a) < 1e-9, "as far beside the middle, and as far on");
      CHECK(std::fabs(std::remainder(plan::YawOf(o.n * -1) + turn - v.yaw, 2 * kPi)) < 1e-9, "and one looks along the picture");
      CHECK(l.map.FloorAt(to) >= 0 && l.map.Clear(to, .3) > .28, "seed %u: hook %zu: inside a wall", l.seed, k);
      // a corner of the canvas is seen where the same corner of the view is: the lines go on
      CHECK(h.Enter(l, Eye(o.at + o.n * 2.0), in, in, &to, &turn) < 0 && h.Enter(l, Eye(q), in, in * -1, &to, &turn) < 0 && h.Enter(l, Eye(q), in * -1, in, &to, &turn) < 0, "not from far off, nor backwards, nor when one looks away");
    }
    CHECK(through > 130, "seed %u: %d pictures were gone through", l.seed, through);
  }
}

TEST(the_canvas_paints_what_it_faces) {
  for (const Level& l : Samples()) {
    Hung h;
    h.Restart(l);
    CHECK(!h.Step(l, 100, false) && !h.painted, "with its face to the wall it paints nothing");
    const int home = l.pictures.back().home;
    CHECK(h.Reach(l, Eye(HookOf(l, home).at + HookOf(l, home).n * 1.5), {-HookOf(l, home).n.x, 0, -HookOf(l, home).n.z}) == home && h.Use(l, home) && h.hand == l.Canvas() && h.moved, "it can be taken");
    // hung on every free hook in turn
    int own = 0, on = 0, yard = 0, bad = 0;
    double far = 0;
    for (size_t k = 0; k < l.hooks.size(); ++k) {
      if (l.hooks[k].mural || h.on[k] >= 0) continue;
      h.Use(l, static_cast<int>(k));
      CHECK(!h.Step(l, 60, true), "never while somebody looks");
      h.Step(l, kAlone - .5, false);
      CHECK(!h.Step(l, .2, true) && !h.Step(l, kAlone - .5, false), "and it has to be left alone for a while");
      h.Step(l, 1, false);
      const View& v = h.canvas;
      const P2 e = v.at - l.hooks[k].at;
      bad += !h.painted || std::fabs(Dot(e, plan::Left(l.hooks[k].n))) > 1e-6 || Dot(plan::Facing(v.yaw), l.hooks[k].n) < .9999 || l.map.FloorAt(v.at) < 0 || l.map.Clear(v.at, .5) < .4;
      far = std::max(far, plan::Length(e));
      ++(v.room == kYardRoom ? yard : v.room == l.hooks[k].room ? own : on);
      if (v.room == kYardRoom) CHECK(RoomOf(l, l.hooks[k].room).kind == Glass, "only from behind the glass");
      h.Use(l, static_cast<int>(k));
    }
    // across from the panes something hangs already; that can be changed for it
    int behind = 0;
    for (size_t k = 0; k < l.hooks.size(); ++k) behind += l.hooks[k].room == l.glass && Farthest(l, l.hooks[k].at, l.hooks[k].n).room == kYardRoom;
    std::printf("    seed %u: %d hooks show their own room, %d another, at most %.0f m away, %d the yard; %d in the long gallery would\n", l.seed, own, on, far, yard, behind);
    CHECK(bad == 0 && own > 20 && on > 20 && behind >= 3, "seed %u: %d wrong", l.seed, bad);
  }
}

// ---------------------------------------------------------------------------------------------- playing it
namespace {
std::unique_ptr<Stage> Laid(uint32_t seed) {
  std::unique_ptr<Stage> st = stage::MakeMuseum();
  st->each = OnThreads;
  CHECK(st->Build(seed), "the level itself, seed %u", seed);
  return st;
}
/** How far it is on foot to one place from anywhere, and somebody who goes there. */
struct Afoot {
  static constexpr double h = planchecks::Walk::h;
  planchecks::Walk on;
  std::vector<int32_t> far; // steps; -1: not from there
  explicit Afoot(const Level& l) : on(l.map, [](const plan::Prop&) { return false; }) {}
  int Near(P2 q) const {
    for (int e = 0; e < 9; ++e) for (int j = -e; j <= e; ++j) for (int i = -e; i <= e; ++i) { const int c = on.At(q) + j * on.nx + i; if (std::max(std::abs(i), std::abs(j)) == e && c >= 0 && c < on.nx * on.nz && on.can[static_cast<size_t>(c)]) return c; }
    return -1;
  }
  void From(P2 to) {
    far.assign(on.can.size(), -1);
    std::vector<int> ring{Near(to)}, next;
    if (ring[0] < 0) return;
    far[static_cast<size_t>(ring[0])] = 0;
    for (int d = 1; !ring.empty(); ++d, ring.swap(next)) {
      next.clear();
      for (int c : ring) for (int e : {-1, 1, -on.nx, on.nx}) { const int o = c + e; if (o < 0 || o >= on.nx * on.nz || !on.can[static_cast<size_t>(o)] || far[static_cast<size_t>(o)] >= 0) continue; far[static_cast<size_t>(o)] = d; next.push_back(o); }
    }
  }
  double Metres(P2 q) const { const int c = Near(q); return c < 0 || far[static_cast<size_t>(c)] < 0 ? -1 : far[static_cast<size_t>(c)] * h; }
  /** Goes there; how often one was stuck on the way. */
  int Lead(Guide& g, double near, const std::function<void(int)>& each = {}) const {
    int stuck = 0;
    for (int leg = 0; leg < 4000 && stuck < 12; ++leg) {
      const V3 e = g.st.ViewNow().eye;
      int c = Near({e.x, e.z});
      if (c < 0 || far[static_cast<size_t>(c)] < 0) return 99;
      if (far[static_cast<size_t>(c)] * h < near) return stuck;
      for (int k = 0; k < 9; ++k) for (int d : {-1, 1, -on.nx, on.nx}) { const int o = c + d; if (o >= 0 && static_cast<size_t>(o) < far.size() && far[static_cast<size_t>(o)] >= 0 && far[static_cast<size_t>(o)] < far[static_cast<size_t>(c)]) { c = o; break; } }
      if (each) each(leg);
      if (!g.Go((c % on.nx + .5) * h, (c / on.nx + .5) * h, .25, 3, true)) ++stuck;
    }
    return 99;
  }
};

struct Play {
  std::unique_ptr<Stage> st;
  Level l;
  Guide g;
  explicit Play(uint32_t seed) : st(Laid(seed)), g(*st) { CHECK(Build(l, seed), "map"); }
  P2 At() const { const V3 e = st->ViewNow().eye; return {e.x, e.z}; }
  bool Is(const char* what) const { return st->Doing().find(what) != std::string::npos; }
  int Room() const { return RoomAt(l, At()); }
  int Entered() const { std::vector<double> v; st->Save(v); return static_cast<int>(v[15]); }
  std::vector<int> On() const { std::vector<double> v; st->Save(v); std::vector<int> o; for (size_t k = 17; k < v.size(); ++k) o.push_back(static_cast<int>(v[k])); return o; }
  int Where(int picture) const { const std::vector<int> o = On(); for (size_t k = 0; k < o.size(); ++k) if (o[k] == picture) return static_cast<int>(k); return -1; }
  int PictureOf(int room) const { for (size_t k = 0; k + 1 < l.pictures.size(); ++k) if (l.pictures[k].view.room == room) return static_cast<int>(k); return -1; }
  /** Right before a hook, looking at it. */
  void Before(int hook, double off, double side = 0) { const Hook& h = HookOf(l, hook); const P2 q = h.at + h.n * off + plan::Left(h.n * -1) * side; st->Stand({q.x, .02, q.z}, plan::YawOf(h.n * -1), 0); g.Wait(.1); }
  /** Straight on into the picture there. */
  bool Into(int hook, double seconds = 6) {
    const Hook& h = HookOf(l, hook);
    const int was = Entered();
    for (double t = 0; t < seconds; t += g.dt) { const P2 to = h.at - h.n * 2; g.Towards(to.x, to.z); if (Entered() != was) return true; }
    return false;
  }
  void Turn(P2 to) { const P2 q = At(); st->Stand({q.x, st->ViewNow().eye.y - kEye, q.z}, plan::YawOf(plan::Unit(to - q)), 0); g.Wait(.04); }
};
} // namespace

TEST(a_picture_is_a_door) {
  // the stage puts one where the picture says, and what one sees then was made ready before
  Play p(20190513);
  int through = 0, late = 0, all = 0;
  const std::vector<int> on = p.On();
  for (size_t k = 0; k < on.size(); k += 3) {
    if (on[k] < 0 || on[k] == p.l.Canvas()) continue;
    const int hook = static_cast<int>(k);
    const Hook& h = HookOf(p.l, hook);
    if (p.l.map.FloorAt(h.at + h.n * 2.1) < 0) continue;
    p.Before(hook, 2.0, .2);
    if (p.Room() != h.room) continue;
    std::vector<stage::Want> want;
    std::set<std::pair<int, int>> ready;
    const museum::View& v = p.l.pictures[static_cast<size_t>(on[k])].view;
    bool in = false;
    const int was = p.Entered();
    for (int t = 0; t < 400 && !in; ++t) {
      want.clear();
      p.st->Wanted(want);
      ready.clear();
      for (const stage::Want& w : want) ready.insert({w.part, p.st->LookOf(w)});
      p.g.Towards(h.at.x - h.n.x * 2, h.at.z - h.n.z * 2);
      in = p.Entered() != was;
    }
    if (!in) { CHECK(false, "hook %d (%s): nobody gets through: at %.2f %.2f, %.2f m off", hook, p.st->Doing().c_str(), p.At().x, p.At().z, Dot(p.At() - h.at, h.n)); continue; }
    ++through;
    const stage::View e = p.st->ViewNow();
    CHECK(p.Room() == v.room && plan::Length(P2{e.eye.x, e.eye.z} - v.at) < .7 && std::fabs(std::remainder(std::atan2(-e.fore.x, -e.fore.z) - v.yaw, 2 * kPi)) < .5, "hook %d: there, and looking that way (%.2f m, room %d not %d)", hook, plan::Length(P2{e.eye.x, e.eye.z} - v.at), p.Room(), v.room);
    want.clear();
    p.st->Wanted(want);
    const P2 f = plan::Facing(v.yaw);
    for (const stage::Want& w : want) {
      if (w.asleep || w.gap > 7) continue;
      if (w.part < static_cast<int>(p.l.map.chunks.size())) { const plan::Chunk& c = p.l.map.chunks[static_cast<size_t>(w.part)]; if (Dot(P2{(c.x0 + c.x1) / 2, (c.z0 + c.z1) / 2} - v.at, f) < 0) continue; }
      else { const Hook& o = p.l.hooks[static_cast<size_t>(w.part) - p.l.map.chunks.size()]; if (Dot(o.at - v.at, f) < 0) continue; }
      ++all;
      late += !ready.count({w.part, p.st->LookOf(w)});
    }
  }
  std::printf("    %d pictures gone through; %d of %d things in sight there were not ready\n", through, late, all);
  CHECK(through > 35 && late < all * .04, "%d through, %d of %d late", through, late, all);
}

TEST(one_picture_under_the_arm) {
  Play p(7);
  const std::vector<int> on = p.On();
  // one of a room that can be walked to, and a hook with nothing
  int from = -1, to = -1;
  for (size_t k = 0; k < on.size(); ++k) {
    const Hook& h = p.l.hooks[k];
    if (h.mural || Shut_(p.l, h.room)) continue;
    if (on[k] < 0 && to < 0) to = static_cast<int>(k);
    if (on[k] >= 0 && from < 0) from = static_cast<int>(k);
  }
  std::vector<int> soon;
  p.Before(from, 1.7);
  CHECK(p.st->Hint() == "take the picture down", "'%s'", p.st->Hint().c_str());
  p.st->Likely(soon);
  p.st->Use();
  p.g.Listen();
  const auto ready = [&] { bool all = true; for (int k = 0; k < p.st->Movers(); ++k) { const stage::Moved m = p.st->MoverAt(k); if (m.piece >= p.st->Kept()) all = all && std::find(soon.begin(), soon.end(), m.piece) != soon.end(); } return all; };
  CHECK(ready() && p.g.Heard("PictureTake") == 1 && p.g.Heard("FarShift") == 1 && p.On()[static_cast<size_t>(from)] < 0 && p.Is("carrying"), "it is in one's hand, and had been made (%s)", p.st->Doing().c_str());
  int moving = 0;
  for (int k = 0; k < p.st->Movers(); ++k) moving += p.st->MoverAt(k).piece >= 0;
  CHECK(moving == 2, "its frame and its paint, once (%d)", moving);
  p.g.Wait(1);
  p.st->Likely(soon);
  CHECK(ready(), "what one carries is always kept");
  // through walls it does not go: in a doorway it is held nearer
  p.Before(to, 1.6);
  CHECK(p.st->Hint() == "hang it here", "'%s'", p.st->Hint().c_str());
  p.st->Likely(soon);
  p.st->Use();
  p.g.Listen();
  CHECK(ready() && p.g.Heard("PictureHang") == 1 && p.g.Heard("FarShift") == 1 && p.On()[static_cast<size_t>(to)] == on[static_cast<size_t>(from)] && !p.Is("carrying"), "it hangs there (%s)", p.st->Doing().c_str());
  p.g.Wait(4);
  moving = 0;
  for (int k = 0; k < p.st->Movers(); ++k) moving += p.st->MoverAt(k).piece >= 0;
  CHECK(moving == 0, "and nothing is under way any more");
  p.Before(to, 2);
  const int was = p.l.pictures[static_cast<size_t>(on[static_cast<size_t>(from)])].view.room;
  CHECK(p.Into(to) && p.Room() == was, "from there it leads where it led (%d, not %d)", p.Room(), was);
  // two at a time: one is changed for the other
  int a = -1;
  for (size_t k = 0; k < on.size() && a < 0; ++k) if (on[k] >= 0 && !p.l.hooks[k].mural && !Shut_(p.l, p.l.hooks[k].room) && static_cast<int>(k) != from) a = static_cast<int>(k);
  p.Before(to, 1.6);
  p.st->Use();
  p.g.Wait(1);
  p.Before(a, 1.6);
  CHECK(p.st->Hint() == "change them", "'%s'", p.st->Hint().c_str());
  p.st->Use();
  p.g.Wait(1);
  CHECK(p.On()[static_cast<size_t>(a)] == on[static_cast<size_t>(from)] && p.Is(("carrying " + std::to_string(on[static_cast<size_t>(a)])).c_str()), "%s", p.st->Doing().c_str());
}

TEST(what_changes_in_pictures_changes_unseen) {
  Play p(20190513);
  // a picture that shows a hook, and somebody who empties it while another looks
  const auto look = [&](int hook) { std::vector<stage::Want> want; p.st->Wanted(want); for (const stage::Want& w : want) if (w.part == static_cast<int>(p.l.map.chunks.size()) + hook) return p.st->LookOf(w) / 2; return -1; };
  const std::vector<int> on = p.On();
  int seen = 0, before = 0;
  for (size_t k = 0; k < on.size() && seen < 6; ++k) {
    if (on[k] < 0 || on[k] == p.l.Canvas()) continue;
    const museum::View& v = p.l.pictures[static_cast<size_t>(on[k])].view;
    int in = -1;
    for (int q : mesh::HooksIn(p.l, v, SizeOf(p.l.pictures[static_cast<size_t>(on[k])].mural))) if (q >= 0 && on[static_cast<size_t>(q)] >= 0 && !p.l.hooks[static_cast<size_t>(q)].mural && q != static_cast<int>(k) && on[static_cast<size_t>(q)] != p.l.Canvas()) in = q;
    if (in < 0) continue;
    p.st->Restart();
    p.Before(static_cast<int>(k), 2.4);
    const int a = look(static_cast<int>(k));
    p.Before(in, 1.5);
    p.st->Use();
    p.g.Wait(.2);
    p.Before(static_cast<int>(k), 2.4);
    const int b = look(static_cast<int>(k));
    ++seen;
    CHECK(a > 0 && b > 0, "both are painted");
    before += a == b;
  }
  std::printf("    %d pictures with a picture in them that was taken down\n", seen);
  CHECK(seen >= 4 && before == 0, "%d of %d still show it", before, seen);
}

TEST(the_whole_way) {
  for (uint32_t seed : {20190513u, 7u}) {
    Play p(seed);
    const std::unique_ptr<Stage> twin = Laid(seed);
    const Level& l = p.l;
    Afoot w(l);
    size_t most = 0;
    int stuck = 0;
    const auto count = [&](int leg) { if (leg % 40 == 0) { std::vector<stage::Want> want; p.st->Wanted(want); most = std::max(most, want.size()); } };
    const auto to = [&](P2 q, double near) { w.From(q); stuck += w.Lead(p.g, near, count); };
    const auto before = [&](int hook) { const Hook& h = HookOf(l, hook); to(h.at + h.n * 1.7, .4); p.Turn(h.at); };
    // off the belt
    for (int k = 0; k < 200 && l.start.Of(p.At()).x < mesh::kBeltEnd + 1.2; ++k) { const P2 q = l.start.At(mesh::kBeltEnd + 1.6, 0); p.g.Towards(q.x, q.z); }
    CHECK(p.st->ViewNow().eye.y < kEye + .1 && p.Is("first store"), "seed %u: down from the belt (%s)", seed, p.st->Doing().c_str());
    // to the picture of a room without doors, into it, and from there into the next
    const int first = p.Where(p.PictureOf(l.shut[0]));
    before(first);
    CHECK(stuck < 12 && p.Into(first) && p.Room() == l.shut[0], "seed %u: into the first shut room, after %.0f s (%s)", seed, p.g.spent, p.st->Doing().c_str());
    const int second = p.Where(p.PictureOf(l.shut[1]));
    before(second);
    CHECK(p.Into(second) && p.Room() == l.shut[1], "seed %u: into the studio, after %.0f s (%s)", seed, p.g.spent, p.st->Doing().c_str());
    Kept(*p.st, *twin, "in the studio");
    // the canvas
    const int canvas = p.Where(l.Canvas());
    before(canvas);
    CHECK(p.st->Hint() == "take the canvas" && !p.Into(canvas, 1.5), "seed %u: nothing is on it, and nobody gets through ('%s')", seed, p.st->Hint().c_str());
    before(canvas);
    p.st->Use();
    CHECK(p.Is("carrying the canvas"), "seed %u: %s", seed, p.st->Doing().c_str());
    Kept(*p.st, *twin, "with the canvas");
    int out = -1;
    for (size_t k = 0; k < l.hooks.size(); ++k) if (l.hooks[k].room == l.shut[1] && l.hooks[k].mural && p.On()[k] >= 0 && !Shut_(l, l.pictures[static_cast<size_t>(p.On()[k])].view.room)) out = static_cast<int>(k);
    CHECK(out >= 0, "a way out of the studio");
    before(out);
    CHECK(p.Into(out) && !Shut_(l, p.Room()), "seed %u: out again (%s)", seed, p.st->Doing().c_str());
    // on to a wall that looks at the glass
    const double at = p.g.spent;
    int glass = -1;
    for (size_t k = 0; k < l.hooks.size(); ++k) if (l.hooks[k].room == l.glass && !l.hooks[k].mural && Farthest(l, l.hooks[k].at, l.hooks[k].n).room == kYardRoom) glass = static_cast<int>(k);
    before(glass);
    CHECK(stuck < 12 && (p.st->Hint() == "hang it here" || p.st->Hint() == "change them"), "seed %u: at the glass, after %.0f s (%s; '%s'; %d times stuck)", seed, p.g.spent - at, p.st->Doing().c_str(), p.st->Hint().c_str(), stuck);
    p.st->Use();
    p.g.Wait(8);
    CHECK(!p.st->WayOutOpen() && p.g.Heard("CanvasPaint") == 0, "seed %u: while one looks nothing comes", seed);
    // round a corner, and back
    const Hook& h = HookOf(l, glass);
    p.Turn(h.at + h.n * 9);
    p.g.Wait(kAlone + 1);
    CHECK(p.st->WayOutOpen() && p.g.Heard("CanvasPaint") == 1, "seed %u: turning one's back on it is enough (%s)", seed, p.st->Doing().c_str());
    Kept(*p.st, *twin, "the yard painted");
    p.Turn(h.at);
    CHECK(p.Into(glass) && p.Room() == kYardRoom && p.Is("yard"), "seed %u: into the yard (%s)", seed, p.st->Doing().c_str());
    Kept(*p.st, *twin, "in the yard");
    to(l.bend, .5);
    to(l.end, .5);
    CHECK(p.st->PastWayOut() && stuck < 14, "seed %u: out (%s, %d times stuck)", seed, p.st->Doing().c_str(), stuck);
    int hung = mesh::kWallsSeen - 1;
    for (size_t k = 0; k < l.pictures.size(); ++k) if (static_cast<int>(k) != l.Canvas() && l.pictures[k].home == glass) hung = mesh::WallsSeen(l, l.pictures[k].view.room);
    LeftAs(*p.st, yr::court::Scene::Museum, hung);
    CHECK(most < 130, "at most %zu parts on the way", most);
    std::printf("    seed %u: %.0f s in all, knowing the way; at most %zu parts at once, %d times stuck\n", seed, p.g.spent, most, stuck);
    p.st->Restart();
    CHECK(!p.st->WayOutOpen() && !p.st->PastWayOut() && p.Is("nothing moved"), "begun again it is as it was");
  }
}

TEST(nowhere_can_one_fall_out) {
  for (uint32_t seed : {11u, 2024u}) {
    Play p(seed);
    Rng r(seed);
    int out = 0;
    for (int t = 0; t < 140; ++t) {
      const P2 q = OpenPoint(p.l.map, r, .35);
      const bool yard = RoomAt(p.l, q) == kYardRoom, shut = Shut_(p.l, RoomAt(p.l, q));
      p.st->Stand({q.x, .02, q.z}, r.Range(-3, 3), 0);
      const int was = p.Entered();
      double yaw = r.Range(-3, 3);
      for (int k = 0; k < 200; ++k) { const V3 e = p.st->ViewNow().eye; if (k % 40 == 0) yaw = r.Range(-3, 3); p.g.Towards(e.x - std::sin(yaw), e.z - std::cos(yaw), true); }
      const V3 e = p.st->ViewNow().eye;
      const bool same = p.Entered() == was, bad = e.y < 1 || e.y > 2.6 || p.Is("?") || (same && (p.Room() == kYardRoom) != yard) || (same && shut && !Shut_(p.l, p.Room()));
      if (bad) std::printf("    from %.1f %.1f to %.1f %.1f %.1f %s\n", q.x, q.z, e.x, e.y, e.z, p.st->Doing().c_str());
      out += bad;
    }
    CHECK(out == 0, "seed %u: %d times one fell out of the museum, or through its glass", seed, out);
  }
}

// ---------------------------------------------------------------------------------------------- what is seen
TEST(shapes_with_their_light) {
  const std::unique_ptr<Stage> st = Laid(20190513);
  const Level& l = Samples()[0];
  Wants(*st, "at the start", 130);
  Meshes(*st, Layout::Museum, 40, 5, 160000);
  // every part of the map, and what hangs there, near and far
  const int chunks = static_cast<int>(l.map.chunks.size());
  std::vector<double> kept;
  st->Save(kept);
  std::vector<std::string> bad(static_cast<size_t>(chunks));
  std::vector<size_t> tris(static_cast<size_t>(chunks));
  OnThreads(chunks, [&](int k) { bad[static_cast<size_t>(k)] = Wrong(st->Part(k, 0), Layout::Museum, &tris[static_cast<size_t>(k)]); });
  size_t all = 0;
  for (int k = 0; k < chunks; ++k) { CHECK(bad[static_cast<size_t>(k)].empty(), "part %d: %s", k, bad[static_cast<size_t>(k)].c_str()); all += tris[static_cast<size_t>(k)]; }
  std::printf("    %d parts: %.2f million triangles\n", chunks, static_cast<double>(all) / 1e6);
  std::vector<std::pair<int, int>> keys;
  for (size_t k = 0; k < l.hooks.size(); k += 5) {
    if (kept[17 + k] < 0) continue;
    const P2 q = l.hooks[k].at + l.hooks[k].n * 1.5;
    st->Stand({q.x, 0, q.z}, plan::YawOf(l.hooks[k].n * -1), 0);
    Wants(*st, "before a picture", 130);
    std::vector<stage::Want> want;
    st->Wanted(want);
    for (const stage::Want& w : want) if (w.part == chunks + static_cast<int>(k)) { const int look = st->LookOf(w); CHECK(look % 2 == 1, "so near it is painted finely"); keys.push_back({w.part, look}); keys.push_back({w.part, look - 1}); }
  }
  std::vector<std::string> wrong(keys.size());
  std::vector<size_t> much(keys.size());
  OnThreads(static_cast<int>(keys.size()), [&](int i) { const size_t k = static_cast<size_t>(i); wrong[k] = Wrong(st->Part(keys[k].first, keys[k].second), Layout::Museum, &much[k]); });
  size_t fine = 0, coarse = 0;
  for (size_t k = 0; k < keys.size(); ++k) { CHECK(wrong[k].empty(), "hook %d: %s", keys[k].first - chunks, wrong[k].c_str()); (k % 2 ? coarse : fine) = std::max(k % 2 ? coarse : fine, much[k]); }
  std::printf("    %zu pictures: at most %zu triangles near by, %zu from afar\n", keys.size() / 2, fine, coarse);
  CHECK(keys.size() > 40 && fine < 30000 && coarse < 12000, "%zu, %zu", fine, coarse);
}

TEST(a_painted_room_looks_as_the_room_does) {
  // the light and the colours that are painted are those of the real walls, floors and ceilings
  const Level& l = Samples()[0];
  glow::Field f;
  mesh::MuseumLight(l, f);
  const mesh::Painter painter(l, f);
  int flat = 0, dark = 0, all = 0;
  for (size_t k = 0; k + 1 < l.pictures.size(); k += 9) {
    const std::vector<glow::V3> c = painter.Look(l.pictures[k].view, SizeOf(l.pictures[k].mural), 24, 28);
    double mean = 0, low = 1e9, high = 0;
    for (const glow::V3& v : c) { mean += v.y / static_cast<double>(c.size()); low = std::min(low, v.y); high = std::max(high, v.y); }
    ++all;
    dark += mean < 1.2;
    flat += high < low * 3;
  }
  std::printf("    %d pictures: %d with nothing to see, %d in the dark\n", all, flat, dark);
  CHECK(flat == 0 && dark == 0, "%d flat, %d dark", flat, dark);
}

int main(int argc, char** argv) { return RunTests(argc, argv, "yr_level12_tests"); }
