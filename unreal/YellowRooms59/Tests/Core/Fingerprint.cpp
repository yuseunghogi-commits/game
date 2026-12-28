// One line for every level and seed: a number made of everything the layout consists of. Built with two
// compilers by Tools/check_compilers.sh: the numbers must agree, or the map somebody plays (made by MSVC) is
// not the map that was tested here. C++ leaves the order open in which arguments are worked out, so no two
// random numbers may be drawn within one of them.
#include "Core/YRGenerate.h"
#include "Core/YRHotel.h"
#include "Core/YRPipes.h"
#include "Core/YRMall.h"
#include "Core/YRSchool.h"
#include "Core/YRPools.h"
#include "Core/YRCourt.h"
#include "Core/YRDrift.h"
#include "Core/YRSea.h"
#include "Core/YRMetro.h"
#include "Core/YRMuseum.h"
#include "Core/YRPort.h"
#include "Core/YRStairs.h"
#include "Core/YRSuburb.h"

#include <cstdio>
#include <cstring>

namespace {
struct Sum {
  uint64_t h = 1469598103934665603ull;
  void Add(double v) { uint64_t b; std::memcpy(&b, &v, 8); h = (h ^ b) * 1099511628211ull; }
  template <class... T> void Add(double v, T... more) { Add(v); Add(static_cast<double>(more)...); }
};
void Map(Sum& s, const yr::plan::Plan& m) {
  for (const yr::plan::Shape& q : m.shapes) { for (yr::plan::P2 p : q.p) s.Add(p.x, p.z); s.Add(q.kind, q.solid, q.height); }
  for (const yr::plan::Prop& p : m.props) s.Add(p.x, p.z, p.turn, p.kind, p.look, p.w, p.d, p.h);
  for (const yr::plan::Lamp& l : m.lamps) s.Add(l.x, l.y, l.z, l.turn, l.power, l.key, l.zone, l.warm);
  for (const yr::plan::Fold& f : m.folds) s.Add(f.x, f.z, f.turn, f.to);
}
void Say(const char* level, uint32_t seed, bool ok, const Sum& s) { std::printf("%-8s %9u %s %016llx\n", level, seed, ok ? "ok" : "--", static_cast<unsigned long long>(s.h)); }
void World(const char* name, uint32_t seed, const yr::LevelProfile& level) {
  yr::World w;
  yr::StartInfo start;
  const bool ok = yr::BuildStartingWorld(w, seed, start, level);
  Sum s;
  for (int k = 0; k < yr::kRN * yr::kRN; ++k) {
    const auto& c = w.Region(k).content;
    for (const auto& q : c.walls) s.Add(q.x0, q.z0, q.x1, q.z1);
    for (const auto& f : c.fixtures) s.Add(f.x, f.z, f.intensity, f.off, f.flicker);
    s.Add(c.pillars.size());
  }
  Say(name, seed, ok, s);
}
} // namespace

int main() {
  for (uint32_t seed : {20190513u, 7u, 3u}) {
    World("level0", seed, yr::Level0());
    World("level1", seed, yr::Level1());
    {
      yr::drift::Map m;
      const bool ok = yr::drift::Build(m, seed);
      Sum s;
      for (const auto& b : m.solids) s.Add(b.b.lo.x, b.b.lo.y, b.b.lo.z, b.b.hi.x, b.b.hi.y, b.b.hi.z);
      for (const auto& f : m.facets) s.Add(f.o.x, f.o.y, f.o.z, f.w, f.h, f.dir, static_cast<int>(f.look));
      s.Add(m.start.feet.x, m.WayOut().eye.o.y, static_cast<double>(yr::drift::PrintOf(m)));
      Say("level0.5", seed, ok, s);
    }
    { yr::pipes::Level l; const bool ok = yr::pipes::Build(l, seed); Sum s; Map(s, l.map); for (const auto& f : l.fittings) s.Add(f.at.x, f.at.z); Say("level2", seed, ok, s); }
    { yr::hotel::Level l; const bool ok = yr::hotel::Build(l, seed); Sum s; Map(s, l.map); for (const auto& p : l.pictures) s.Add(p.at.x, p.w, p.look); for (const auto& p : l.shuts) s.Add(p.at.x, p.number); for (const auto& o : l.openings) s.Add(o.a.x); Say("level3", seed, ok, s); }
    { yr::school::Level l; const bool ok = yr::school::Build(l, seed); Sum s; Map(s, l.map); for (const auto& w : l.windows) s.Add(w.at.x, w.at.z, w.count, w.sun); for (const auto& h : l.hung) s.Add(h.at.x, h.y, h.look); for (const auto& p : l.shuts) s.Add(p.at.x, p.number); for (int e : l.week.ends) s.Add(e); Say("level4", seed, ok, s); }
    { yr::mall::Level l; const bool ok = yr::mall::Build(l, seed); Sum s; Map(s, l.map); for (const auto& p : l.signs) s.Add(p.at.x, p.at.z, p.name, p.w); for (const auto& p : l.shuts) s.Add(p.at.x, p.w, p.look); for (const auto& p : l.skies) s.Add(p.at.x, p.l, p.turn); for (const auto& p : l.lines) s.Add(p.a.x, p.b.z); s.Add(l.handle[0].x, l.handle[1].z, l.start.x); Say("level5", seed, ok, s); }
    { yr::suburb::Level l; const bool ok = yr::suburb::Build(l, seed); Sum s; Map(s, l.map); for (const auto& h : l.houses) s.Add(h.at.x, h.at.z, h.turn, h.look, h.number, h.differs); for (const auto& w : l.windows) s.Add(w.at.x, w.y, w.lit, w.look); for (const auto& f : l.fences) s.Add(f.a.x, f.b.z, f.high); for (const auto& p : l.posts) { s.Add(p.at.x); for (const auto& b : p.boards) s.Add(static_cast<int>(b.what), b.turn, b.name); } s.Add(l.in, l.out, l.start.x, l.start.yaw); Say("level6", seed, ok, s); }
    { yr::pools::Level l; const bool ok = yr::pools::Build(l, seed); Sum s; Map(s, l.map); for (double y : l.floor) s.Add(y); for (const auto& w : l.windows) s.Add(w.at.x, w.at.z, w.count, w.sun); for (const auto& c : l.columns) s.Add(c.at.x, c.at.z, c.r, c.sides); for (const auto& f : l.flights) s.Add(f.at.x, f.at.z, f.count); for (const auto& b : l.slabs) s.Add(b.at.x, b.turn, b.top); for (const auto& w : l.waters) for (const auto& p : w.springs) s.Add(p.at.x, p.start); s.Add(l.start.x, l.start.yaw, l.door.x); Say("level7", seed, ok, s); }
    {
      yr::stairs::Level l;
      const bool ok = yr::stairs::Build(l, seed, [](int n, const std::function<void(int)>& job) { for (int k = 0; k < n; ++k) job(k); });
      Sum s;
      for (const auto& o : l.storeys) Map(s, o.map);
      for (const auto& w : l.wells) s.Add(w.at.x, w.at.z, w.turn, w.doors, w.barred);
      for (const auto& c : l.cans) s.Add(c.at.x, c.at.z, c.storey);
      s.Add(l.right, l.crook, l.startWell, l.startStorey, yr::stairs::PrintOf(l));
      Say("level8", seed, ok, s);
    }
    {
      yr::sea::Level l;
      const bool ok = yr::sea::Build(l, seed, [](int n, const std::function<void(int)>& job) { for (int k = 0; k < n; ++k) job(k); });
      Sum s;
      for (const auto& c : l.crossings) s.Add(c.at.x, c.at.z, c.turn, c.span, c.hull);
      for (const auto& t : l.trails) for (const auto& q : t.prints) s.Add(q.at.x, q.at.z, q.turn);
      for (const auto& t : l.things) s.Add(t.at.x, t.at.z, t.size);
      s.Add(l.out.at.x, l.out.turn, l.startZ, yr::sea::PrintOf(l));
      Say("level9", seed, ok, s);
    }
    {
      yr::metro::Level l;
      const bool ok = yr::metro::Build(l, seed, [](int n, const std::function<void(int)>& job) { for (int k = 0; k < n; ++k) job(k); });
      Sum s;
      for (const auto& o : l.storeys) Map(s, o.map);
      for (const auto& m : l.marks) s.Add(static_cast<int>(m.what), m.at, m.half, m.left);
      for (double c : l.cuts) s.Add(c);
      for (const auto& p : l.halls) s.Add(p.mid.x, p.mid.z, p.turn, p.half, p.deep, p.both, p.tone);
      for (const auto& p : l.stairs) s.Add(p.foot.x, p.foot.z, p.turn, p.wide, p.still);
      for (const auto& g : l.signs) s.Add(g.at.x, g.at.z, g.turn, g.storey, g.tone);
      s.Add(l.last.x, l.airport.z, l.walk, l.cases, yr::metro::PrintOf(l));
      Say("level10", seed, ok, s);
    }
    {
      yr::port::Level l;
      const bool ok = yr::port::Build(l, seed, [](int n, const std::function<void(int)>& job) { for (int k = 0; k < n; ++k) job(k); });
      Sum s;
      for (const auto& o : l.storeys) Map(s, o.map);
      for (const auto& p : l.stairs) s.Add(p.foot.x, p.foot.z, p.turn, p.wide, p.still);
      for (const auto& g : l.gates) s.Add(g.at.x, g.at.z, g.turn, g.pier, g.to, g.along, g.first);
      for (const auto& c : l.cases) s.Add(c.at.x, c.at.z, c.turn, c.storey, static_cast<int>(c.look), c.tag);
      for (const auto& c : l.shutters) s.Add(c.at.x, c.at.z, c.turn, c.storey, c.wide, c.way);
      for (const auto& c : l.desks) s.Add(c.at.x, c.at.z, c.island);
      for (const auto& c : l.walks) s.Add(c.a.x, c.a.z, c.b.x, c.b.z);
      for (const auto& g : l.signs) s.Add(g.at.x, g.at.z, g.turn, g.storey, g.tone);
      s.Add(l.walk, yr::port::PrintOf(l));
      Say("level11", seed, ok, s);
    }
    {
      yr::museum::Level l;
      const bool ok = yr::museum::Build(l, seed);
      Sum s;
      Map(s, l.map);
      for (const auto& o : l.rooms) s.Add(o.at.x, o.at.z, o.turn, o.w, o.d, o.kind, o.tone, o.shape);
      for (const auto& h : l.hooks) s.Add(h.at.x, h.at.z, h.n.x, h.n.z, h.room, h.mural);
      for (const auto& p : l.pictures) s.Add(p.view.at.x, p.view.at.z, p.view.yaw, p.view.room, p.home, p.frame, p.mural);
      for (const auto& w : l.ways) s.Add(w.a.x, w.a.z, w.b.x, w.b.z);
      s.Add(l.gate.x, l.gate.z, l.end.x, l.end.z, l.walk, yr::museum::PrintOf(l));
      Say("level12", seed, ok, s);
    }
    {
      yr::court::Level l;
      const bool ok = yr::court::Build(l, seed);
      Sum s;
      Map(s, l.map);
      for (double y : l.floor) s.Add(y);
      for (const auto& b : l.bays) s.Add(b.at.x, b.at.z, b.n.x, static_cast<int>(b.what), b.across, b.lit, b.look);
      yr::court::Deeds d;
      for (int k = 0; k < yr::court::kScenes; ++k) d.how[static_cast<size_t>(k)] = (k * 3 + static_cast<int>(seed % 7)) % yr::court::kHows[k];
      yr::court::State t = yr::court::Begin(l, d);
      for (const auto& w : t.shows) s.Add(w.scene, w.marks, w.how);
      yr::court::Climb(l, t, 0);
      for (int k = 0; k < static_cast<int>(l.yards.size()); ++k) yr::court::Draw(l, t, k);
      for (const auto& w : t.shows) s.Add(w.scene, w.marks, w.how);
      s.Add(l.home);
      s.Add(l.start.x, l.right, t.Right(l));
      Say("level13", seed, ok, s);
    }
  }
}
