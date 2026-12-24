// Tests for Level 6's meshes and collision (YRSuburbMesh): what every plan level has to pass (PlanMeshChecks.h) as far as
// there are ceilings, and the estate's own: ground and houses under the open sky, the two houses that are one, flags, doors.
#include "PlanMeshChecks.h"

#include "Mesh/YRSuburbMesh.h"

using namespace planchecks;
using namespace yr::mesh;
namespace suburb = yr::suburb;
namespace plan = yr::plan;
using suburb::House;

static const suburb::Level& Map() {
  static suburb::Level l;
  static const bool ok = suburb::Build(l, 20190513u);
  CHECK(ok, "the game's own level");
  return l;
}
static const Built& All() {
  static Built b;
  if (!b.map) b.Make(Map().map, [&](int k) { return BuildSuburbChunk(Map(), k); });
  return b;
}
static int KindAt(P2 q) { const int s = Map().map.FloorAt(q); return s < 0 ? -1 : Map().map.shapes[static_cast<size_t>(s)].kind; }
/** A point in the terms of a house: along its front, up, and into it. */
static P2 In(const House& h, P2 q) { const P2 e{std::cos(h.turn), std::sin(h.turn)}, d = q - h.at; return {plan::Dot(d, e), plan::Cross(e, d)}; }

TEST(buffers_and_surfaces) {
  BuffersAndSurfaces(All(), yr::Layout::Suburb, {Surface::Siding, Surface::Shingle, Surface::Asphalt, Surface::Paving, Surface::Lawn, Surface::Hedge, Surface::Crown, Surface::Panes, Surface::Waysign, Surface::BrickWall, Surface::Timber,
                                                 Surface::Foliage, Surface::Ground, Surface::CarPaint, Surface::BellPaper, Surface::WovenCarpet, Surface::Panelling, Surface::Parquet, Surface::FloorTile, Surface::Tile, Surface::Cloth, Surface::Books,
                                                 Surface::Plate, Surface::KeyGlow, Surface::ShadeGlass, Surface::TubeLens}, 150000, 700);
}
TEST(nothing_lies_twice) { NothingLiesTwice(All()); }
TEST(rooms_are_closed_and_streets_are_laid) {
  Closed(All(), nullptr, 0, [](int k) { const int kind = Map().map.shapes[static_cast<size_t>(k)].kind; return kind == suburb::Lawn ? Walled::Bare : suburb::Outdoors(kind) ? Walled::Laid : Walled::Room; });
}
TEST(collision_where_the_walls_are) { CollisionWhereTheWallsAre(All()); }
TEST(nothing_in_the_way_is_a_ghost) { // but for leaves, the twigs of the small trees in rooms, and what is behind a hedge
  std::vector<P2> small;
  for (const plan::Prop& o : Map().map.props) if (o.kind == static_cast<int>(suburb::Thing::Tree) && o.h < 3) small.push_back({o.x, o.z});
  NothingInTheWayIsAGhost(All(), [&](P2 q, Surface s) { return s == Surface::Crown || s == Surface::Foliage || KindAt(q) < 0 || (s == Surface::Timber && std::any_of(small.begin(), small.end(), [&](P2 t) { return plan::Length(t - q) < 1; })); });
}
TEST(lamps_and_lenses) { LampsAndLenses(All(), .02, .06); }
TEST(folds_alike_inside) { FoldsAlikeInside(All(), 60); }
TEST(a_chunk_is_quick) { AChunkIsQuick(All(), [](int k) { return BuildSuburbChunk(Map(), k); }); }
TEST(light_pool_covers_the_view) { LightPoolCoversTheView(Map().map, 14, 56, 3, [](const yr::plan::Lamp& l) { return l.zone == 1; }); }
TEST(each_level_has_its_own) { CHECK(!Used(Surface::Siding, yr::Layout::Mall) && !Used(Surface::Crown, yr::Layout::School) && !Used(Surface::Terrazzo, yr::Layout::Suburb) && !Used(Surface::Display, yr::Layout::Suburb), "surfaces"); }

/** The lawn lies under all of the map, once, and nothing one walks on lies lower or much higher than the ground: where the road was mended, by a few millimetres. */
TEST(the_ground) {
  double lawn = 0;
  for (const ChunkBuild& c : All().chunks) {
    const Buffer& b = Surf(c.main, Surface::Lawn);
    for (size_t t = 0; t < b.Tris(); ++t) { const Tri q = TriAt(b, t); lawn += Facing3(q)[1] / 2; for (int k = 0; k < 3; ++k) CHECK(std::abs(q.p[k][1] + kLawnDepth) < 1e-6, "flat"); }
    for (Surface s : {Surface::Asphalt, Surface::Paving, Surface::Ground}) { const Buffer& g = Surf(c.main, s); for (size_t v = 0; v < g.Verts(); ++v) CHECK(g.pos[v * 3 + 1] == 0 || (s == Surface::Asphalt && g.pos[v * 3 + 1] < .006), "%s at %.3f", SurfaceName(s), g.pos[v * 3 + 1]); }
  }
  CHECK(std::abs(lawn - suburb::kSide * suburb::kSide) < 1, "%.0f m2 of lawn", lawn);
}

/** What stands in the plan is seen: looked at from open ground, every outer wall, fence and shed is met where the plan has it. */
TEST(houses_and_fences_are_seen_where_they_stand) {
  const plan::Plan& m = Map().map;
  // every upright face near the height of the eyes, by 4 m cells
  constexpr int n = 180;
  std::vector<std::vector<Tri>> cell(n * n);
  for (const ChunkBuild& c : All().chunks) for (int s = 0; s < kSurfaces; ++s) {
    const Buffer& b = c.main.surf[s];
    if (static_cast<Surface>(s) == Surface::Foliage) continue;
    for (size_t t = 0; t < b.Tris(); ++t) {
      if (static_cast<Surface>(s) == Surface::Crown && (b.uv0[b.idx[t * 3] * 2] < .5f || b.uv0[b.idx[t * 3] * 2 + 1] < .5f)) continue; // leaves, but not wire
      const Tri q = TriAt(b, t);
      double lo[3] = {1e9, 1e9, 1e9}, hi[3] = {-1e9, -1e9, -1e9};
      for (int k = 0; k < 3; ++k) for (int c2 = 0; c2 < 3; ++c2) { lo[c2] = std::min(lo[c2], q.p[k][c2]); hi[c2] = std::max(hi[c2], q.p[k][c2]); }
      if (hi[1] < .5 || lo[1] > .5) continue;
      for (int j = std::max(0, static_cast<int>(lo[2] / 4)); j <= std::min(n - 1, static_cast<int>(hi[2] / 4)); ++j) for (int i = std::max(0, static_cast<int>(lo[0] / 4)); i <= std::min(n - 1, static_cast<int>(hi[0] / 4)); ++i) cell[static_cast<size_t>(j) * n + static_cast<size_t>(i)].push_back(q);
    }
  }
  Rng r(17);
  int tried = 0, unseen = 0;
  while (tried < 4000) {
    const P2 q{r.Range(9, m.w - 9), r.Range(9, m.d - 9)};
    const int kind = KindAt(q);
    if (kind < 0 || !suburb::Outdoors(kind)) continue;
    const double a = r.Range(0, 2 * kPi), to = m.Ray(q, {std::cos(a), std::sin(a)}, 30);
    if (to >= 30 || to < .5) continue;
    const P2 d{std::cos(a), std::sin(a)}, at = q + d * to;
    if (std::any_of(Map().fences.begin(), Map().fences.end(), [&](const suburb::Fence& f) { return f.kind == suburb::Line::Pickets && plan::SegmentDistance(at, f.a, f.b) < .2; })) continue; // one sees through these
    ++tried;
    // look from half a metre before the wall to as far behind it
    const double eye[3] = {at.x - d.x * .5, .5, at.z - d.z * .5};
    bool met = false;
    for (int j = -1; j <= 1 && !met; ++j) for (int i = -1; i <= 1 && !met; ++i) for (const Tri& t : cell[static_cast<size_t>(static_cast<int>(at.z / 4) + j) * n + static_cast<size_t>(static_cast<int>(at.x / 4) + i)]) {
      const std::array<double, 3> k = Facing3(t);
      const double nd = k[0] * d.x + k[2] * d.z;
      if (nd > -1e-9) continue; // its front
      const double h = (k[0] * (t.p[0][0] - eye[0]) + k[1] * (t.p[0][1] - eye[1]) + k[2] * (t.p[0][2] - eye[2])) / nd;
      if (h < .02 || h > .95) continue;
      const double p[3] = {eye[0] + d.x * h, .5, eye[2] + d.z * h};
      bool in = true;
      for (int e = 0; e < 3 && in; ++e) {
        const double* u = t.p[e], *v = t.p[(e + 1) % 3];
        const double ex[3] = {v[0] - u[0], v[1] - u[1], v[2] - u[2]}, w[3] = {p[0] - u[0], p[1] - u[1], p[2] - u[2]};
        in = (ex[1] * w[2] - ex[2] * w[1]) * k[0] + (ex[2] * w[0] - ex[0] * w[2]) * k[1] + (ex[0] * w[1] - ex[1] * w[0]) * k[2] >= -1e-9;
      }
      if (in) { met = true; break; }
    }
    if (!met && ++unseen <= 8) std::printf("      nothing is seen at %.2f %.2f, towards %.2f %.2f\n", at.x, at.z, d.x, d.z);
  }
  std::printf("    %d of %d looks at a wall outside go through\n", unseen, tried);
  CHECK(unseen <= tried / 60, "%d", unseen); // between two boards, along a wall, past the rounded corner of a hedge
}

/** No roof, wall or window of a house reaches into another's way: all of a house keeps to its own ground. */
TEST(houses_keep_to_their_ground) {
  int high = 0, inside = 0;
  for (const ChunkBuild& c : All().chunks) {
    const Buffer& b = Surf(c.main, Surface::Shingle);
    for (size_t v = 0; v < b.Verts(); ++v) high += b.pos[v * 3 + 1] < 1.6 || b.pos[v * 3 + 1] > suburb::kSky;
    // no boards of an outer wall stand in a room that is not a passage or an odd one, nor across a doorway
    const Buffer& s = Surf(c.main, Surface::Siding);
    for (size_t t = 0; t < s.Tris(); ++t) {
      const Tri q = TriAt(s, t);
      const double x = (q.p[0][0] + q.p[1][0] + q.p[2][0]) / 3, y = (q.p[0][1] + q.p[1][1] + q.p[2][1]) / 3, z = (q.p[0][2] + q.p[1][2] + q.p[2][2]) / 3;
      const int kind = y < 2 ? KindAt({x, z}) : -1;
      if (kind > suburb::Gap && kind != suburb::Passage && kind != suburb::Folded && kind != suburb::Odd && inside++ < 5) std::printf("      boards at %.2f %.2f %.2f in a room of kind %d\n", x, y, z, kind);
    }
  }
  CHECK(high == 0 && inside == 0, "%d corners of roofs too low or too high, %d boards in rooms", high, inside);
}

/** All of a house's front, in its own terms, whatever is drawn there. */
static std::multiset<std::array<int, 8>> Front(int k) {
  const suburb::Level& L = Map();
  const House& h = L.houses[static_cast<size_t>(k)];
  std::multiset<std::array<int, 8>> all;
  std::set<int> chunks;
  for (double u : {-9.0, 0.0, 9.0}) for (double v : {-12.0, -5.0, 0.0, 6.0}) { const int s = L.map.FloorAt(suburb::At(h, u, v)); if (s >= 0) chunks.insert(L.map.ChunkOf(s)); }
  chunks.insert(h.chunk);
  for (int c : chunks) for (int s = 0; s < kSurfaces; ++s) {
    const Surface of = static_cast<Surface>(s);
    if (of != Surface::Siding && of != Surface::BrickWall && of != Surface::Shingle && of != Surface::Wood && of != Surface::Panes && of != Surface::Plate && of != Surface::ConcreteWall && of != Surface::Gloss) continue;
    const Buffer& b = All().chunks[static_cast<size_t>(c)].main.surf[s];
    for (size_t v = 0; v < b.Verts(); ++v) {
      const P2 q = In(h, {b.pos[v * 3], b.pos[v * 3 + 2]}), n = In(h, h.at + P2{b.nrm[v * 3], b.nrm[v * 3 + 2]});
      if (std::abs(q.x) > h.w / 2 + .6 || q.z > -h.d / 2 + .07 || q.z < -h.d / 2 - 1.9 || b.pos[v * 3 + 1] < .12) continue;
      const auto R = [](double x) { return static_cast<int>(std::lround(x * 50 + .137)); };
      all.insert({s, R(q.x), R(b.pos[v * 3 + 1]), R(q.z), R(n.x * .2), R(b.col[v * 4] * .3), R(b.col[v * 4 + 1] * .3), R(b.col[v * 4 + 3] * .3)});
    }
  }
  return all;
}
static int Differ(int a, int b) {
  const std::multiset<std::array<int, 8>> x = Front(a), y = Front(b);
  std::vector<std::array<int, 8>> d;
  std::set_symmetric_difference(x.begin(), x.end(), y.begin(), y.end(), std::back_inserter(d));
  return static_cast<int>(d.size());
}
/** From the street the two are the same to the last board; the others show what is different about them. */
TEST(the_two_houses_that_are_one) {
  const suburb::Level& L = Map();
  const size_t whole = Front(L.in).size();
  const int one = Differ(L.in, L.out);
  std::printf("    %zu corners in the front of each, %d differ\n", whole, one);
  CHECK(whole > 800 && one == 0, "%d of %zu", one, whole);
  int least = 1 << 30;
  for (size_t k = 0; k < L.houses.size(); ++k) {
    const House& h = L.houses[k];
    if (h.twin < static_cast<int>(k) || static_cast<int>(k) == L.in || static_cast<int>(k) == L.out) continue;
    const int d = h.differs + L.houses[static_cast<size_t>(h.twin)].differs;
    if (d == 2) { // the chimney stands on the roof, behind the front
      double brick[2] = {0, 0};
      for (int s = 0; s < 2; ++s) {
        const House& o = L.houses[s ? static_cast<size_t>(h.twin) : k];
        const Buffer& b = Surf(All().chunks[static_cast<size_t>(o.chunk)].main, Surface::BrickWall);
        for (size_t v = 0; v < b.Verts(); ++v) { const P2 q = In(o, {b.pos[v * 3], b.pos[v * 3 + 2]}); if (std::abs(q.x) < o.w / 2 && std::abs(q.z) < o.d / 2 && b.pos[v * 3 + 1] > suburb::EavesOf(o) + .5) ++brick[s]; }
      }
      CHECK((brick[0] > 0) != (brick[1] > 0), "one chimney for two houses");
      continue;
    }
    least = std::min(least, Differ(static_cast<int>(k), h.twin));
  }
  std::printf("    of those only alike at least %d differ\n", least);
  CHECK(least >= 8, "%d", least);
}
TEST(numbers_can_be_read) { // on the letter boxes and over the doors, digits the right way round
  int back = 0, all = 0;
  for (const ChunkBuild& c : All().chunks) {
    const Buffer& b = Surf(c.main, Surface::Plate);
    for (size_t v = 0; v + 4 <= b.Verts(); v += 4) {
      ++all;
      // u grows to the right of whoever looks at it
      size_t left = v, right = v;
      for (size_t k = v; k < v + 4; ++k) { if (b.uv0[k * 2] < b.uv0[left * 2] - 1e-6f) left = k; if (b.uv0[k * 2] > b.uv0[right * 2] + 1e-6f) right = k; }
      const P2 along{b.pos[right * 3] - b.pos[left * 3], b.pos[right * 3 + 2] - b.pos[left * 3 + 2]}, n{b.nrm[v * 3], b.nrm[v * 3 + 2]};
      back += n.z * along.x - n.x * along.z <= 0;
    }
  }
  CHECK(all > 2000 && back == 0, "%d of %d mirrored", back, all);
}
TEST(the_boards_point_the_way) { // the arrow is at the end the board's turn points to, on either side of it
  const suburb::Level& L = Map();
  int wrong = 0, seen = 0;
  for (const suburb::Post& o : L.posts) for (const suburb::Board& s : o.boards) {
    if (s.what == suburb::Shows::Street) continue;
    const Buffer& b = Surf(All().chunks[static_cast<size_t>(L.map.ChunkOf(o.shape))].main, Surface::Waysign);
    const P2 way{std::cos(s.turn), std::sin(s.turn)};
    for (size_t v = 0; v + 4 <= b.Verts(); v += 4) {
      double u = 0, w = 0, x = 0, z = 0;
      for (size_t k = v; k < v + 4; ++k) { u += b.uv0[k * 2] / 4; w += b.uv0[k * 2 + 1] / 4; x += b.pos[k * 3] / 4; z += b.pos[k * 3 + 2] / 4; }
      const int cell = static_cast<int>(w * kWayRows) * kWayCols + static_cast<int>(u * kWayCols);
      if (std::hypot(x - o.at.x, z - o.at.z) > .8 || cell != (s.what == suburb::Shows::Twins ? kWayTwins : kWaySwings)) continue;
      ++seen;
      size_t right = v;
      for (size_t k = v; k < v + 4; ++k) if (b.uv0[k * 2] > b.uv0[right * 2] + 1e-6f) right = k;
      wrong += plan::Dot(P2{b.pos[right * 3] - x, b.pos[right * 3 + 2] - z}, way) <= 0;
    }
  }
  CHECK(seen > 300 && wrong == 0, "%d of %d point the other way", wrong, seen);
}
TEST(flags) {
  const suburb::Level& L = Map();
  for (int k : {0, L.boxOf[static_cast<size_t>(L.in)], L.boxOf[static_cast<size_t>(L.out)]}) {
    double top[3];
    int i = 0;
    for (double up : {0.0, .5, 1.0}) {
      const Piece p = BuildSuburbFlag(L, k, up);
      PieceIsSound(p, "flag");
      const suburb::V3 at = suburb::PlaceOf(L, k);
      double far = 0;
      top[i] = -9;
      const Buffer& b = Surf(p, Surface::Gloss);
      for (size_t v = 0; v < b.Verts(); ++v) { far = std::max(far, std::hypot(b.pos[v * 3] - at.x, b.pos[v * 3 + 1] - at.y, b.pos[v * 3 + 2] - at.z)); top[i] = std::max<double>(top[i], b.pos[v * 3 + 1] - at.y); }
      CHECK(far < .32, "%.2f m from its box", far);
      ++i;
    }
    CHECK(top[0] < .09 && top[1] > top[0] && top[2] > top[1] && top[2] > .17, "it goes up: %.2f %.2f %.2f", top[0], top[1], top[2]);
  }
}
TEST(the_front_doors) {
  const suburb::Level& L = Map();
  const Solids solid(All());
  const DoorLeaf a = BuildSuburbDoor(L, true), b = BuildSuburbDoor(L, false);
  for (const DoorLeaf* d : {&a, &b}) {
    const suburb::DoorOut& o = d == &a ? L.latch : L.door;
    PieceIsSound(d->piece, "front door");
    const P2 in{std::cos(o.turn), std::sin(o.turn)}, across = plan::Left(in), sill{o.x, o.z};
    double lo = 9, hi = -9, top = 0, out = 9, back = -9;
    for (const Buffer& q : d->piece.surf) for (size_t v = 0; v < q.Verts(); ++v) {
      const P2 p = P2{q.pos[v * 3] + d->x, q.pos[v * 3 + 2] + d->z} - sill;
      lo = std::min(lo, plan::Dot(p, across)); hi = std::max(hi, plan::Dot(p, across)); top = std::max<double>(top, q.pos[v * 3 + 1]); out = std::min(out, plan::Dot(p, in)); back = std::max(back, plan::Dot(p, in));
    }
    CHECK(lo > -o.w / 2 && hi < o.w / 2 && hi - lo > o.w - .02 && top < o.h && top > o.h - .02 && out > -.06 && back < .16, "it fills its doorway: %.3f %.3f, %.3f high, %.3f %.3f", lo, hi, top, out, back);
    // shut, nobody gets through; open, everybody
    for (double t = -.55; t <= .55; t += .1) { const P2 q = sill + in * .05 + across * t; CHECK(In(d->shut, q.x, 1, q.z, .01) && !solid.Has(q.x, 1, q.z), "at %.2f", t); }
    // it swings into the house
    const double s = d->swing * 1.3, c = std::cos(s), e = std::sin(s);
    double deep = 0;
    for (const Buffer& q : d->piece.surf) for (size_t v = 0; v < q.Verts(); ++v) { const double x = q.pos[v * 3], z = q.pos[v * 3 + 2]; const P2 p = P2{d->x + x * c - z * e, d->z + x * e + z * c} - sill; deep = std::max(deep, plan::Dot(p, in)); CHECK(plan::Dot(p, in) > -.12, "out into the street by %.2f", -plan::Dot(p, in)); }
    CHECK(deep > .9, "%.2f m into the house", deep);
  }
  for (int s = 0; s < kSurfaces; ++s) CHECK(a.piece.surf[s].Verts() == b.piece.surf[s].Verts() && a.piece.surf[s].col == b.piece.surf[s].col && a.piece.surf[s].uv0 == b.piece.surf[s].uv0, "the same door twice");
}

int main(int argc, char** argv) { return RunTests(argc, argv, "yr_level6_mesh_tests"); }
