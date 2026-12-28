// Tests for Level 3's meshes and collision (YRHotelMesh): what every plan level has to pass (PlanMeshChecks.h), and the
// inn's own: doors with their numbers, pictures that hang crooked, and the wall where a door is now and then.
#include "PlanMeshChecks.h"

#include "Mesh/YRHotelMesh.h"

using namespace planchecks;
using namespace yr::mesh;
namespace hotel = yr::hotel;
namespace plan = yr::plan;

struct Sample { hotel::Level level; Built built; };
static ChunkBuild Make(int k);
static Sample& The() {
  static Sample s;
  if (s.built.map) return s;
  CHECK(hotel::Build(s.level, 20190513u), "the game's own level");
  s.built.map = &s.level.map;
  s.built.Make(s.level.map, Make);
  return s;
}
static ChunkBuild Make(int k) { static const hotel::Keeper none; return BuildHotelChunk(The().level, k, none); }

TEST(buffers_and_surfaces) {
  BuffersAndSurfaces(The().built, yr::Layout::Inn, {Surface::BellPaper, Surface::WovenCarpet, Surface::Panelling, Surface::Parquet, Surface::Picture, Surface::Wood, Surface::Plaster, Surface::Tile, Surface::Cloth, Surface::Gloss, Surface::ShadeGlass, Surface::Plate, Surface::KeyGlow, Surface::Timber, Surface::Paper, Surface::Stain}, 240000, 560);
  CHECK(!Used(Surface::BellPaper, yr::Layout::Pipes) && !Used(Surface::BellPaper, yr::Layout::Bays) && !Used(Surface::BellPaper, yr::Layout::Partitions) && !Used(Surface::PeelPaint, yr::Layout::Inn) && !Used(Surface::Wallpaper, yr::Layout::Inn), "each level has its own");
}
TEST(nothing_lies_twice) { NothingLiesTwice(The().built); }
TEST(floors_ceilings_and_walls_closed) { Closed(The().built); }
TEST(collision_where_the_walls_are) { CollisionWhereTheWallsAre(The().built); }
TEST(nothing_in_the_way_is_a_ghost) {
  NothingInTheWayIsAGhost(The().built, [](P2 q, Surface s) { // leaves give way
    if (s == Surface::Cloth) for (const plan::Prop& p : The().level.map.props) if (p.kind == static_cast<int>(hotel::Thing::Plant) && std::hypot(p.x - q.x, p.z - q.z) < .6) return true;
    return false;
  });
}
TEST(lamps_and_lenses) { LampsAndLenses(The().built, .01, .06); }
TEST(shades_are_whole) {
  int looked = 0;
  for (const ChunkBuild& c : The().built.chunks) for (const LensRef& l : c.warm) {
    const yr::plan::Lamp& o = The().level.map.lamps[static_cast<size_t>(l.fixture)];
    if (!o.within || ++looked > 6) continue;
    const int bad = ShowsItsBack(Surf(c.main, Surface::ShadeGlass), l.first, l.count, o.x, o.y, o.z, 1.6);
    CHECK(bad == 0, "lamp %d shows its back from %d places", l.fixture, bad);
  }
  CHECK(looked > 6, "%d shades", looked);
}
TEST(folded_passages_alike_inside) { FoldsAlikeInside(The().built, 60); }
// some 200 rooms were walled up by mistake once; with their lamps a few more places want more than there are (5 of 300, farthest lamps only)
TEST(light_pool_covers_the_view) { LightPoolCoversTheView(The().level.map, 9, 40, 6); }
TEST(a_chunk_is_quick) { AChunkIsQuick(The().built, Make); }

/** All that stands in a room keeps to the room it was given: nothing pokes through a wall. */
TEST(furniture_keeps_to_its_place) {
  const Sample& s = The();
  int out = 0;
  for (const plan::Prop& p : s.level.map.props) {
    // seen from above, no box of it reaches past its foot
    const std::vector<TurnedBox>& all = s.built.chunks[static_cast<size_t>(s.level.map.ChunkOf(p.shape))].solid;
    for (const TurnedBox& b : all) if (std::hypot(b.x - p.x, b.z - p.z) < 1e-6) { const double c = std::abs(std::cos(b.turn - p.turn)), n = std::abs(std::sin(b.turn - p.turn)); out += c * b.hx + n * b.hz > p.w / 2 + .001 || n * b.hx + c * b.hz > p.d / 2 + .001; }
  }
  CHECK(out == 0, "%d boxes are larger than what they stand for", out);
}

/** The number on a door is its own: three figures of the sheet, in order. */
TEST(doors_carry_their_numbers) {
  const Sample& s = The();
  int wrong = 0, seen = 0;
  for (const ChunkBuild& c : s.built.chunks) {
    const Buffer& b = Surf(c.main, Surface::Plate);
    size_t at = 0;
    for (int k : s.level.dressing[static_cast<size_t>(c.chunk)].shuts) {
      const hotel::Shut& d = s.level.shuts[static_cast<size_t>(k)];
      if (s.level.map.shapes[static_cast<size_t>(d.shape)].kind == hotel::Back) continue; // these have none
      ++seen;
      int number = 0;
      double last = -1e9;
      for (int i = 0; i < 3; ++i, at += 4) {
        if (at + 4 > b.Verts()) { ++wrong; break; }
        double u = 0, v = 0, along = 0;
        for (size_t q = at; q < at + 4; ++q) { u += b.uv0[q * 2] / 4; v += b.uv0[q * 2 + 1] / 4; along += (b.pos[q * 3] * d.n.z - b.pos[q * 3 + 2] * d.n.x) / 4; }
        number = number * 10 + static_cast<int>(v * kMarkRows) * kMarkCols + static_cast<int>(u * kMarkCols) - kMarkDigits;
        wrong += along < last; // read from left to right by whoever stands before it
        last = along;
      }
      wrong += number != d.number;
    }
    wrong += at != b.Verts();
  }
  std::printf("    %d numbers\n", seen);
  CHECK(wrong == 0 && seen > 3000, "%d of %d are wrong", wrong, seen);
}

TEST(what_is_out_of_order_shows) {
  const Sample& s = The();
  const int picture = static_cast<int>(s.level.pictures.size()) / 2;
  const hotel::Picture& p = s.level.pictures[static_cast<size_t>(picture)];
  hotel::Keeper k;
  k.Touch(hotel::PictureThing(picture));
  const int chunk = s.level.map.ChunkOf(p.shape);
  const ChunkBuild a = Make(chunk), b = BuildHotelChunk(s.level, chunk, k);
  int moved = 0, far = 0;
  for (int i = 0; i < kSurfaces; ++i) {
    const Buffer &x = a.main.surf[i], &y = b.main.surf[i];
    CHECK(x.Verts() == y.Verts() && x.idx.size() == y.idx.size(), "%s: the rest stays as it is", SurfaceName(static_cast<Surface>(i)));
    if (x.Verts() != y.Verts()) continue;
    for (size_t v = 0; v < x.Verts(); ++v) {
      const double d = std::hypot(x.pos[v * 3] - y.pos[v * 3], x.pos[v * 3 + 1] - y.pos[v * 3 + 1], x.pos[v * 3 + 2] - y.pos[v * 3 + 2]);
      if (d < 1e-6) continue;
      ++moved;
      far += std::hypot(x.pos[v * 3] - p.at.x, x.pos[v * 3 + 2] - p.at.z) > 1;
    }
  }
  CHECK(moved > 20 && far == 0, "%d corners moved, %d of them not of the picture", moved, far);
  double least = 9, most = 0;
  for (int i = 0; i < 50; ++i) { least = std::min(least, std::abs(CrookedBy(i))); most = std::max(most, std::abs(CrookedBy(i))); }
  CHECK(least > .15 && most < .3, "%.2f to %.2f", least, most);
}

TEST(the_way_out) {
  const Sample& s = The();
  const hotel::DoorOut& d = s.level.door;
  TheDoor(s.built, BuildHotelDoor(s.level), {d.x, d.z}, d.turn, d.w, d.h);
  PieceIsSound(BuildHotelFrame(s.level), "frame");
  TheBlank(s.built, BuildHotelBlank(s.level), s.level.face, s.level.out, hotel::kGapWide, 2.4);
}

int main(int argc, char** argv) { return RunTests(argc, argv, "yr_level3_mesh_tests"); }
