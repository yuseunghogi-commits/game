// Tests for Level 4's meshes and collision (YRSchoolMesh): what every plan level has to pass (PlanMeshChecks.h), and the
// school's own: windows, how surfaces lie to the sun, what the boards, timetables and dials say, the clock and the way out.
#include "PlanMeshChecks.h"

#include "Mesh/YRSchoolMesh.h"

using namespace planchecks;
using namespace yr::mesh;
namespace school = yr::school;
namespace plan = yr::plan;

struct Sample { school::Level level; Built built; };
static ChunkBuild Make(int k);
static Sample& The() {
  static Sample s;
  if (s.built.map) return s;
  CHECK(school::Build(s.level, 20190513u), "the game's own level");
  s.built.map = &s.level.map;
  s.built.Make(s.level.map, Make);
  return s;
}
static ChunkBuild Make(int k) { return BuildSchoolChunk(The().level, k, school::kStopped); }
static double Glass(int side) { // m2 of windows in a wall
  static std::map<int, double> of;
  const school::Level& L = The().level;
  if (of.empty()) for (const school::Window& w : L.windows) {
    int at = -1;
    for (int k : L.map.chunks[static_cast<size_t>(L.map.ChunkOf(w.shape))].sides) { const plan::Side& s = L.map.sides[static_cast<size_t>(k)]; const double t = plan::Dot(w.at - s.a, plan::Unit(s.b - s.a)); if (s.shape == w.shape && s.y0 <= 0 && plan::Dot(s.n, w.n) > .9999 && std::abs(plan::Dot(w.at - s.a, s.n)) < 1e-4 && t > 0 && t < plan::Length(s.b - s.a)) at = k; }
    CHECK(at >= 0, "a window without a wall");
    const int kind = L.map.shapes[static_cast<size_t>(w.shape)].kind;
    of[at] += w.count * school::kPane * (school::HeadOf(kind) - school::kSill + (kind == school::Yard ? 1.8 : 0));
  }
  const auto it = of.find(side);
  return it == of.end() ? 0 : it->second;
}

TEST(buffers_and_surfaces) {
  BuffersAndSurfaces(The().built, yr::Layout::School, {Surface::FloorTile, Surface::Louvre, Surface::Books, Surface::Ground, Surface::Chalk, Surface::WindowGlass, Surface::Plaster, Surface::Wood, Surface::Timber, Surface::Parquet, Surface::Panelling, Surface::Cloth, Surface::Gloss, Surface::ShadeGlass, Surface::Plate, Surface::Stain}, 490000, 480);
  CHECK(!Used(Surface::Chalk, yr::Layout::Inn) && !Used(Surface::BellPaper, yr::Layout::School) && !Used(Surface::Louvre, yr::Layout::Pipes), "each level has its own");
}
TEST(nothing_lies_twice) { NothingLiesTwice(The().built); }
TEST(floors_ceilings_and_walls_closed) { Closed(The().built, Glass); }
TEST(collision_where_the_walls_are) { CollisionWhereTheWallsAre(The().built); }
TEST(nothing_in_the_way_is_a_ghost) {
  NothingInTheWayIsAGhost(The().built, [](P2 q, Surface s) { // the hands of a bell or a lifted lid keep to their things; branches begin over one's head; grass gives way
    if (s == Surface::Foliage) return true;
    for (const plan::Prop& p : The().level.map.props) if (p.kind == static_cast<int>(school::Thing::Tree) && std::hypot(p.x - q.x, p.z - q.z) < .5) return true;
    return false;
  });
}
TEST(lamps_and_lenses) { LampsAndLenses(The().built, .01, .06, [](const plan::Lamp& l) { return !l.warm; }); }
TEST(folded_passages_alike_inside) { FoldsAlikeInside(The().built, 60); }
TEST(light_pool_covers_the_view) { LightPoolCoversTheView(The().level.map, 9, 40, 4); }
TEST(a_chunk_is_quick) { AChunkIsQuick(The().built, Make); }

TEST(furniture_keeps_to_its_place) {
  const Sample& s = The();
  int out = 0;
  std::map<int, double> far;
  for (const plan::Prop& p : s.level.map.props) {
    const std::vector<TurnedBox>& all = s.built.chunks[static_cast<size_t>(s.level.map.ChunkOf(p.shape))].solid;
    for (const TurnedBox& b : all) if (std::hypot(b.x - p.x, b.z - p.z) < 1e-6) { const double c = std::abs(std::cos(b.turn - p.turn)), n = std::abs(std::sin(b.turn - p.turn)); out += c * b.hx + n * b.hz > p.w / 2 + .001 || n * b.hx + c * b.hz > p.d / 2 + .001; }
  }
  CHECK(out == 0, "%d boxes are larger than what they stand for", out);
}

/** Behind every pane is wall enough for the recess it lies in. */
TEST(windows_lie_in_their_walls) {
  const school::Level& L = The().level;
  int thin = 0, panes = 0;
  for (const school::Window& w : L.windows) for (int i = 0; i < w.count; ++i) for (double e : {-.72, -.35, 0.0, .35, .72}) {
    ++panes;
    const P2 q = w.at + plan::Left(w.n) * ((i - (w.count - 1) / 2.0) * school::kPitch + e);
    thin += L.map.FloorAt(q - w.n * .078) >= 0 || L.map.FloorAt(q + w.n * .02) != w.shape;
  }
  CHECK(thin == 0, "%d of %d places have no wall behind them", thin, panes);
}

/** Every corner knows its place before the windows of its room, and the sum the material does with that is the one of the level. */
TEST(surfaces_know_the_sun) {
  const Sample& s = The();
  int bad = 0, open = 0, sunny = 0, lit = 0, panes = 0, sizes = 0;
  const school::Sun sun = school::SunAt(school::kStopped);
  std::multimap<int, int> rows; // by place, a metre at a time
  for (size_t i = 0; i < s.level.windows.size(); ++i) for (double e : {-.02, .02}) { const int x = static_cast<int>(s.level.windows[i].at.x + .5 + e); if (e < 0 || x != static_cast<int>(s.level.windows[i].at.x + .5 - e)) rows.insert({x, static_cast<int>(i)}); }
  for (const ChunkBuild& c : s.built.chunks) for (int k = 0; k < kSurfaces; ++k) {
    const Buffer& b = c.main.surf[k];
    sizes += b.sun.size() != b.Verts() * 4;
    if (b.sun.size() != b.Verts() * 4) continue;
    for (size_t v = 0; v < b.Verts(); v += 7) {
      const float* t = &b.sun[v * 4];
      const double code = std::hypot(t[2], t[3]);
      if (code == 0) continue;
      if (code < .5) { ++open; continue; } // in a yard
      int count = 0;
      double head = 0;
      SunDecode(code, count, head);
      const P2 n{t[2] / code, t[3] / code};
      if (t[1] < -.5) { ++panes; if (static_cast<Surface>(k) != Surface::WindowGlass && bad++ % 3000 == 0) std::printf("      %s at %.2f %.2f %.2f lies %.2f m behind its windows, room of kind %d\n", SurfaceName(static_cast<Surface>(k)), b.pos[v * 3], b.pos[v * 3 + 1], b.pos[v * 3 + 2], -t[1], s.level.map.shapes[static_cast<size_t>(std::max(0, s.level.map.FloorAt({b.pos[v * 3], b.pos[v * 3 + 2]})))].kind); continue; }
      ++sunny;
      // the row it names is there
      const P2 q{b.pos[v * 3], b.pos[v * 3 + 2]}, at = q - plan::Left(n) * t[0] - n * t[1];
      bool found = false;
      const auto here = rows.equal_range(static_cast<int>(at.x + .5));
      for (auto i = here.first; i != here.second && !found; ++i) {
        const school::Window& w = s.level.windows[static_cast<size_t>(i->second)];
        if (std::hypot(w.at.x - at.x, w.at.z - at.z) > .01) continue;
        found = w.count == count && std::abs(head - school::HeadOf(s.level.map.shapes[static_cast<size_t>(w.shape)].kind)) < 1e-9 && plan::Dot(w.n, n) > .9999;
      }
      if (!found && bad++ % 4000 == 0) std::printf("      %s at %.2f %.2f %.2f says %.2f %.2f, %d windows to %.2f, normal %.3f %.3f\n", SurfaceName(static_cast<Surface>(k)), q.x, b.pos[v * 3 + 1], q.z, t[0], t[1], count, head, n.x, n.z);
      lit += school::SunThrough(t[0], t[1], b.pos[v * 3 + 1], n, count, head, sun) > .5;
    }
  }
  std::printf("    %d corners in sunny rooms looked at, %d of them in the sun; %d of panes\n", sunny, lit, panes);
  CHECK(sizes == 0 && bad == 0 && sunny > 100000 && lit > 2000 && panes > 500 && open > 5000, "%d buffers without, %d wrong, %d %d %d", sizes, bad, sunny, lit, panes);
  // counts and heights survive the trip, as 16 bit floats too
  for (int n = 1; n <= 12; ++n) for (double h : {2.55, 2.75, 3.55, 4.25, 5.25}) for (double a = 0; a < 6; a += .37) {
    const double code = SunCode(n, h);
    const auto Half = [](double x) { const double e = std::pow(2, std::floor(std::log2(std::abs(x) + 1e-9)) - 10); return std::round(x / e) * e; };
    int count = 0; double head = 0;
    SunDecode(std::hypot(Half(code * std::cos(a)), Half(code * std::sin(a))), count, head);
    CHECK(count == n && std::abs(head - h) < 1e-9, "%d %.2f come back as %d %.2f", n, h, count, head);
  }
}

/** Which cells of the chalk sheet a chunk shows, and where. */
struct Drawn { int cell; P2 at; double y; };
static std::vector<Drawn> CellsOf(const Piece& p) {
  std::vector<Drawn> out;
  const Buffer& b = Surf(p, Surface::Chalk);
  for (size_t v = 0; v + 4 <= b.Verts(); v += 4) {
    double u = 0, w = 0; Drawn d{0, {0, 0}, 0};
    for (size_t k = v; k < v + 4; ++k) { u += b.uv0[k * 2] / 4; w += b.uv0[k * 2 + 1] / 4; d.at = d.at + P2{b.pos[k * 3], b.pos[k * 3 + 2]} * .25; d.y += b.pos[k * 3 + 1] / 4; }
    d.cell = static_cast<int>(w * kChalkRows) * kChalkCols + static_cast<int>(u * kChalkCols);
    out.push_back(d);
  }
  return out;
}
TEST(boards_and_timetables_tell_the_day) {
  const Sample& s = The();
  int boards = 0, tables = 0, wrong = 0;
  for (const ChunkBuild& c : s.built.chunks) {
    const std::vector<Drawn> all = CellsOf(c.main);
    const Buffer& paint = Surf(c.main, Surface::Plaster);
    for (int k : s.level.dressing[static_cast<size_t>(c.chunk)].hung) {
      const school::OnWall& h = s.level.hung[static_cast<size_t>(k)];
      const P2 right = plan::Left(h.n) * -1; // of whoever stands before it
      if (h.kind != school::Hung::Board && h.kind != school::Hung::Timetable) continue;
      std::map<int, double> days;
      for (const Drawn& d : all) { const P2 q = d.at - h.at; if (std::abs(plan::Dot(q, h.n)) < .03 && plan::Dot(q, h.n) > 0 && std::abs(plan::Dot(q, right)) < h.w / 2 && std::abs(d.y - h.y) < h.h / 2 && d.cell < 5) days[d.cell] = plan::Dot(q, right); }
      if (h.kind == school::Hung::Board) { ++boards; wrong += days.size() != 1 || !days.count(s.level.week.today); continue; }
      ++tables;
      wrong += days.size() != 5;
      double last = -9;
      for (const auto& d : days) { wrong += d.second <= last; last = d.second; }
      // fields under each sign
      int fields[5] = {};
      for (size_t t = 0; t + 1 < paint.Tris(); ++t) {
        const size_t v = paint.idx[t * 3];
        if (v != paint.idx[t * 3 + 3] || (paint.idx[t * 3 + 5] != v + 3 && paint.idx[t * 3 + 4] != v + 3)) continue;
        const P2 q = P2{paint.pos[v * 3] / 2 + paint.pos[v * 3 + 6] / 2, paint.pos[v * 3 + 2] / 2 + paint.pos[v * 3 + 8] / 2} - h.at;
        const double z = plan::Dot(q, h.n), x = plan::Dot(q, right), y = paint.pos[v * 3 + 1] / 2 + paint.pos[v * 3 + 7] / 2 - h.y;
        if (std::abs(z - .010) > .0005 || std::abs(x) > h.w / 2 || std::abs(y) > h.h / 2) continue;
        for (int d = 0; d < 5; ++d) if (days.count(d) && std::abs(x - days[d]) < .02) ++fields[d];
      }
      for (int d = 0; d < 5; ++d) if (fields[d] != s.level.week.lessons[d] && wrong++ < 5) std::printf("      %d fields for a day of %d\n", fields[d], s.level.week.lessons[d]);
    }
  }
  std::printf("    %d boards, %d timetables\n", boards, tables);
  CHECK(wrong == 0 && boards > 1500 && tables > 400, "%d things say something else", wrong);
}

/** Reads a dial: the angles of its two hands, from the corners of dark enamel round its middle. */
TEST(clocks_show_the_time) {
  CHECK(std::abs(HourHand(0) - kPi) < 1e-9 && std::abs(MinuteHand(0)) < 1e-9 && std::abs(HourHand(360)) < 1e-9 && std::abs(MinuteHand(345) - 1.5 * kPi) < 1e-9, "six o'clock, noon, a quarter to twelve");
  const Sample& s = The();
  int wrong = 0, read = 0;
  for (int t : {700, 570, 645}) for (size_t k = 0; k < s.level.hung.size() && read < 60 * (t == 700 ? 1 : t == 570 ? 2 : 3); ++k) {
    const school::OnWall& h = s.level.hung[k];
    if (h.kind != school::Hung::Dial) continue;
    ++read;
    const ChunkBuild c = BuildSchoolChunk(s.level, s.level.map.ChunkOf(h.shape), t);
    const Buffer& b = Surf(c.main, Surface::Gloss);
    const P2 right = plan::Left(h.n) * -1;
    double far = 0, angle = 0;
    for (size_t v = 0; v < b.Verts(); ++v) { // the longest hand's tip lies foremost
      const P2 q = P2{b.pos[v * 3], b.pos[v * 3 + 2]} - h.at;
      const double x = plan::Dot(q, right), y = b.pos[v * 3 + 1] - h.y, z = plan::Dot(q, h.n), r = std::hypot(x, y);
      if (z < .029 || z > .034 || r > h.w * .42 || std::abs(x) > .2 || b.col[v * 4] > .1f) continue;
      if (r > far) { far = r; angle = std::atan2(x, y); }
    }
    const double off = std::remainder(angle - MinuteHand(t), 2 * kPi);
    if (far < h.w * .3 || std::abs(off) > .06) { if (wrong++ < 4) std::printf("      at %d a dial's long hand points to %.2f, not %.2f (%.3f m)\n", t, angle, MinuteHand(t), far); }
  }
  CHECK(wrong == 0 && read > 100, "%d of %d", wrong, read);
}

TEST(the_works_of_the_clock) {
  const Sample& s = The();
  const P2 at{s.level.clock.x, s.level.clock.z}, right = plan::Left(s.level.clock.n) * -1;
  for (double t : {700.0, 0.0, 333.3, 510.0}) {
    const Piece p = BuildSchoolClock(s.level, t);
    PieceIsSound(p, "clock");
    double out = 0, in = 0, high = 0, wide = 0;
    for (const Buffer& q : p.surf) for (size_t v = 0; v < q.Verts(); ++v) { const P2 d = P2{q.pos[v * 3], q.pos[v * 3 + 2]} - at; out = std::max(out, plan::Dot(d, s.level.clock.n)); in = std::min(in, plan::Dot(d, s.level.clock.n)); high = std::max<double>(high, q.pos[v * 3 + 1]); wide = std::max(wide, std::abs(plan::Dot(d, right))); }
    CHECK(out < .33 && in > -.01 && high < school::HighOf(school::Clock) && wide < 1.55, "it takes %.2f %.2f %.2f %.2f m", in, out, high, wide);
  }
  // the hand wheels are where they are taken hold of
  const Piece p = BuildSchoolClock(s.level, 700);
  const Buffer& g = Surf(p, Surface::Gloss);
  for (school::Part w : {school::Part::Hours, school::Part::Minutes}) {
    const school::V3 m = school::PlaceOf(s.level, w);
    double lo[2] = {9, 9}, hi[2] = {-9, -9};
    int n = 0;
    for (size_t v = 0; v < g.Verts(); ++v) if (g.col[v * 4] > .5f && g.col[v * 4 + 1] < .15f) { const double x = plan::Dot(P2{g.pos[v * 3], g.pos[v * 3 + 2]} - P2{m.x, m.z}, right), y = g.pos[v * 3 + 1] - m.y; if (std::hypot(x, y) > .3) continue; ++n; lo[0] = std::min(lo[0], x); hi[0] = std::max(hi[0], x); lo[1] = std::min(lo[1], y); hi[1] = std::max(hi[1], y); }
    CHECK(n > 50 && std::abs(lo[0] + hi[0]) < .02 && std::abs(lo[1] + hi[1]) < .02 && hi[0] > .19, "%d corners from %.2f %.2f to %.2f %.2f", n, lo[0], lo[1], hi[0], hi[1]);
  }
}

TEST(the_way_out) {
  const Sample& s = The();
  const school::DoorOut& d = s.level.door;
  const Solids solid(s.built);
  const P2 sill{d.x, d.z}, in{std::cos(d.turn), std::sin(d.turn)}, across = plan::Left(in);
  const DoorLeaf leaf[2] = {BuildSchoolDoor(s.level, 0), BuildSchoolDoor(s.level, 1)};
  int open = 0;
  for (double v = -d.w / 2 - .1; v <= d.w / 2 + .1; v += .01) { const P2 q = sill + in * -.02 + across * v; open += !In(leaf[0].shut, q.x, 1, q.z, 1e-6) && !In(leaf[1].shut, q.x, 1, q.z, 1e-6) && !solid.Has(q.x, 1, q.z) && std::abs(v) < d.w / 2 - .01; }
  CHECK(open == 0, "%d gaps beside the leaves", open);
  for (const DoorLeaf& l : leaf) {
    PieceIsSound(l.piece, "leaf");
    const double side = plan::Dot(P2{l.x, l.z} - sill, across), to = side > 0 ? -1 : 1; // which way it reaches from its hinge
    double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
    for (const Buffer& b : l.piece.surf) for (size_t v = 0; v < b.Verts(); ++v) { const double x = to * plan::Dot(P2{b.pos[v * 3], b.pos[v * 3 + 2]}, across); x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min<double>(y0, b.pos[v * 3 + 1]); y1 = std::max<double>(y1, b.pos[v * 3 + 1]); }
    CHECK(std::abs(std::abs(side) - d.w / 2) < 1e-6 && x0 > 0 && x0 < .02 && x1 < d.w / 2 && x1 > d.w / 2 - .02 && y0 >= 0 && y0 < .03 && y1 < d.h && y1 > d.h - .03, "leaf at %.2f: %.3f to %.3f, %.3f to %.3f", side, x0, x1, y0, y1);
    const double a = l.swing * 80 * kPi / 180;
    const P2 e = across * to, tip = P2{l.x, l.z} + P2{e.x * std::cos(a) - e.z * std::sin(a), e.x * std::sin(a) + e.z * std::cos(a)} * (d.w / 2);
    CHECK(plan::Dot(tip - sill, in) > .6, "it opens towards what is behind it");
  }
  for (double u = .3; u < 5; u += .1) for (double v : {-.45, 0.0, .45}) { const P2 q = sill + in * u + across * v; CHECK(s.level.map.FloorAt(q) >= 0 && !solid.Has(q.x, 1, q.z), "blocked %.1f m behind the door", u); }
}

int main(int argc, char** argv) { return RunTests(argc, argv, "yr_level4_mesh_tests"); }
