// Engine-independent construction of what a region looks like and what it collides with.
//
// The spatial core (YRSpatial) holds the logical layout. This module turns one region's logical
// content into:
//   - render meshes, one buffer per surface kind (wallpaper, carpet, ceiling tiles, grid tees,
//     troffer housings and lenses, ...), with normals and two UV sets;
//   - collision boxes, built from the core's solids (the same footprints the occupancy grid and
//     every spatial rule use), not from the render meshes;
//   - the moving wall of a gradual phenomenon, and the stand-ins for the neighbour-owned boundary
//     walls, as separate pieces so the game can offset or switch them.
//
// Units are metres in the core frame: plan (x, z), y up, as the core. EngineFrame() converts a
// buffer to Unreal's frame (centimetres, X = x, Y = z, Z = y). That mapping is a reflection, so it
// also reverses every triangle's winding to keep the faces pointing the same way.
//
// Everything here is plain C++17 (no Unreal types) and is tested in Tests/Core.
#pragma once

#include "Core/YRGenerate.h"
#include "Core/YRWorld.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace yr {
namespace mesh {

enum class Surface : uint8_t {
  Wallpaper,      // partitions, pillars, arch walls, passage walls
  Baseboard,
  Carpet,
  CeilingTile,    // mineral-fibre panels (the slab's underside)
  CeilingGrid,    // exposed tee grid, 24 mm, on the 0.6 m module
  HoleDark,       // the inside of floor holes
  TrofferHousing, // painted steel frame and louvre bars
  TrofferLens,    // opal diffuser; vertex colour red = brightness 0..1 (driven at runtime)
  // Level 1
  ConcreteFloor,  // vertex colour alpha: how readily water stands on it (0..1)
  RoadPaint,      // stall lines, flush with the floor and on the same texture grid
  ConcreteWall,   // walls, columns, closed rooms, wheel stops
  ConcreteCeiling, // slab and beams; alpha as on the floor (a stain above every puddle)
  ColumnMark,     // painted band with the column's number; UV0 picks characters from a 8 x 4 sheet
  Metal,          // pipes, ducts, doors, tube housings
  Timber,         // crates and pallets
  TubeLens,       // bare fluorescent tubes; vertex colour red = brightness, as TrofferLens
  BlockWall,      // painted blockwork: walls put in between the columns; tinted like ConcreteWall
  Stain,          // darkens what lies behind it: oil, cracks, runs of water and rust; UV0 picks from a 4 x 4 sheet, vertex colour red = strength
  CarPaint,       // bodies, under their dust
  CarGlass,       // their panes: seen through, but for the dust on them (its colour in the mesh; alpha: how much of the pane it covers)
  CarTrim,        // tyres, plastic, covers
  KeyGlow,        // the keypad's keys and display: characters of the ColumnMark sheet that glow in the vertex colour
  // Level 2 (which also uses the concrete, metal, timber, stains and tubes of Level 1)
  PeelPaint,      // old gloss paint coming off plaster; painted in the vertex colour like ConcreteWall
  BrickWall,      // bare brick, tinted
  PipeWrap,       // canvas round a hot pipe
  RustMetal,
  WarmTube,       // the tubes of the yellow districts; as TubeLens
  // Level 3; all tinted by the vertex colour. From Wood on, plain stock for the later levels too
  BellPaper,      // wallpaper with sprigs of bell flowers
  WovenCarpet,
  Panelling,      // the lower part of the walls: the texture stands on the floor, 0.95 m high
  Parquet,
  Picture,        // twelve pictures, 4 x 3: UV0 picks one
  Wood,           // polished, the grain along u
  Plaster,        // smooth and painted
  Tile,           // glazed, 10 cm
  Cloth,
  Gloss,          // brass, china, enamel
  ShadeGlass,     // lamp shades of milk glass; vertex colour red = brightness, as TubeLens
  Plate,          // number plates: characters of the ColumnMark sheet, dark on the vertex colour
  // Level 4 and later; tinted by the vertex colour
  FloorTile,      // cement tiles with a pattern, 20 cm
  Louvre,         // slats, 5 cm each, seen from in front
  Books,          // a shelf full: spines, 0.3 m high
  Ground,         // trodden earth with leaves
  Chalk,          // strokes of chalk or crayon in the vertex colour, nothing between them: UV0 picks from a 4 x 4 sheet
  WindowGlass,    // panes with a bright haze behind them; glows as the sun stands to it (Buffer::sun)
  // Level 5 and later; tinted by the vertex colour
  Terrazzo,       // polished stone chips in slabs of 0.6 m
  Panels,         // ceiling panels of 0.6 m in their grid
  Moss,           // grows out of what lies under it: vertex colour alpha = how far it has come (0 none, 1 all of it)
  Foliage,        // leaves and nothing between them, both sides drawn: UV0 picks from a 4 x 2 sheet
  Goods,          // what stands on a shop's shelves, four rows of 0.3 m, 1.2 m long
  Display,        // the inside of a shop behind its window, 4 x 2 pictures; vertex colour alpha = how lit
  SignBox,        // a shop's name in light, 2 x 12 names; vertex colour alpha = how lit
  Inlay,          // brass or paint let into the floor and nothing between it, 4 x 2 pictures
  Poster,         // twelve posters, 4 x 3
  Water,          // standing water, dark
  // Level 6 and later; tinted by the vertex colour
  Siding,         // painted boards of 0.15 m, one over the other
  Shingle,        // roofs; v runs down the slope
  Asphalt,        // wet; vertex colour alpha as ConcreteFloor
  Paving,         // slabs of 0.6 m; alpha as well
  Lawn,
  Hedge,          // leaves close together
  Crown,          // leaves on their twigs and nothing between them, both sides drawn: UV0 picks from a 2 x 2 sheet
  Panes,          // a window as it is seen from outside, 4 x 2 pictures; vertex colour alpha = how lit
  Waysign,        // the boards of signposts, 2 x 9; vertex colour alpha = how lit
  // Level 7 and later
  PoolTile,       // glazed, 10 cm, tinted; vertex colour alpha = how much light the water throws on it
  Mosaic,         // 2.5 cm, tinted; alpha as well
  Ripple,         // the top of water that moves: vertex colour = two sets of ripples, UV0 = how far they have come (RippleCode)
  // Level 13; tinted by the vertex colour
  MossBed,        // ground with nothing but moss on it
  LimeWall,       // white concrete under old limewash
  Drape,          // curtains: coarse linen; vertex colour alpha = how much light comes through from behind
  // Every later level
  Paper,          // what was printed or written, and gaps in walls, and nothing round them: UV0 picks from an 8 x 4 sheet
  // Level 0.5, and the corridor that leads there
  PileCarpet,     // cut pile, tinted
  // Level 9: both mirror the sky, the more the lower one looks across them (M_YROwnWet)
  Mud,            // the ribbed bed of a sea; vertex colour alpha = how much water stands on it
  Sea,            // open water that moves
  // Level 11
  Slab,           // polished stone in slabs of 60 cm, tinted
  // Level 12
  Damask,         // cloth on a wall with a large pattern of our own, tinted
  Oil,            // brushed paint: what is painted comes with the mesh
  // Levels 10 to 12
  Glass,          // clear panes: one sees through them, and a little of what is in front of them in them. Each side is a face of its own
  // Wherever something grows that has wood
  Bark,           // of trees, its furrows along u, tinted
  Rock,           // stone out of the sea, tinted
  Mirror,         // silver behind glass; vertex colour alpha = how sound the silver is: it goes from the edges first
  // The creatures (YRBeastMesh.h); tinted by the vertex colour
  Skin,           // pores and fine wrinkles
  Hair,           // strips of hair, the hairs along u; both sides drawn
  Grin,           // nothing but light in the vertex colour: eyes and teeth in the dark
  Count
};
constexpr int kSurfaces = static_cast<int>(Surface::Count);
const char* SurfaceName(Surface s);
/** Texture repeat (m) of a surface's UV0; UV1 is the same plan/height coordinate over kMacroRepeat. */
double RepeatMetres(Surface s);
constexpr double kMacroRepeat = 4.0;
constexpr double kPanelHigh = 0.95; // of Panelling
constexpr int kPictureCols = 4, kPictureRows = 3;
/** Is this surface part of that kind of level? (The game loads materials for these only.) */
bool Used(Surface s, Layout layout);
/** The engine lights nothing there: what falls on a surface comes with its mesh (Buffer::sun, M_YROwn). Levels 8 to 12. */
inline bool OwnLight(Layout layout) { return layout >= Layout::Stairs; }
/** The surface that glows in that kind of level (its colours follow the lights). */
Surface LensSurface(Layout layout);
/** Characters on the ColumnMark sheet: A-L, then 0-9, then blank paint; for the keypad a cross, a hook and a solid cell. */
constexpr int kMarkCols = 8, kMarkRows = 4, kMarkDigits = 12, kMarkBlank = 22, kMarkCross = 23, kMarkEnter = 24, kMarkSolid = 25;
/** Cells of the Stain sheet. */
constexpr int kStainCols = 4, kStainRows = 4;
constexpr int kStainOil = 0, kStainRust = 3, kStainCrack = 4, kStainTyres = 6, kStainRun = 7, kStainRustRun = 8, kStainSoot = 9, kStainShade = 10, kStainPatch = 11, kStainRing = 12, kStainScuff = 13, kStainAlgae = 14, kStainMoss = 15;

struct Buffer {
  std::vector<float> pos;  // xyz
  std::vector<float> nrm;  // xyz
  std::vector<float> uv0;  // uv (detail texture)
  std::vector<float> uv1;  // uv (large-scale variation)
  std::vector<float> col;  // rgba
  std::vector<float> sun;  // empty, or four a vertex: how it lies to the windows of its room (SunCode). In levels that bring
                           // their own light, that light: red, green, blue, and how much of it comes straight from a lamp
                           // or the sun, 0 to 1 (in Level 0.5: how much mist lies before it)
  std::vector<float> way;  // empty, or three a vertex, with the light in `sun`: where it comes from (kWayMost)
  std::vector<uint32_t> idx;
  size_t Verts() const { return pos.size() / 3; }
  size_t Tris() const { return idx.size() / 3; }
  bool Empty() const { return idx.empty(); }
  void Clear();
};

/**
 * How sunlight finds a surface, without shadows: every room has one row of windows at most, and the material
 * follows the ray from a point back to the wall they are in (school::SunThrough is the same sum). The four
 * numbers: metres along that wall from the middle of the row, metres from the wall, and the wall's normal in
 * plan times SunCode. All zero: no sun.
 */
double SunCode(int count, double head);
constexpr double kOpenSky = .3; // the code of what stands under the open sky
/** Surfaces whose material does this where a level has a sun: MI_YR<name>Sun takes the place of MI_YR<name>. */
bool Sunlit(Surface s);
/** Back again. */
void SunDecode(double code, int& count, double& head);
constexpr int kChalkCols = 4, kChalkRows = 4;
/** Cells of the Chalk sheet: the signs of the five days, lines of writing, sums, a smear; crayon drawings; a map, a bird. */
constexpr int kChalkDay = 0, kChalkWriting = 5, kChalkSums = 6, kChalkSmear = 7, kChalkDrawing = 8, kDrawings = 6, kChalkMap = 14, kChalkBird = 15;

/** Cells of the sheets of Level 5. */
constexpr int kLeafCols = 4, kLeafRows = 4; // the upper half of the sheet
constexpr int kLeafIvy = 0, kLeafGrass = 1, kLeafTwig = 2, kLeafWeeds = 3, kLeafFallen = 4, kLeafHeap = 5, kLeafDeadTwig = 6, kLeafCreeper = 7;
/** The lower half: single leaves and fronds laid out flat, in cells half as wide. */
constexpr int kFrondCols = 8, kFrondRows = 4;
constexpr int kFrondBroad = 16, kFrondBroadDead = 19, kFrondPalm = 20, kFrondPalmDead = 22, kFrondBroadToo = 23, kFrondFern = 24, kFrondFernDead = 27, kFrondSword = 28, kFrondStrap = 30;
constexpr int kGoodsRows = 4; // packets; jars and bottles; boxes; pots and toys
/** What the sheet of wrappers (T_YRDisplays) shows: round cans and bottles, on bags, bars and boxes; what a machine that sells
    them has on its front; what hangs in a ticket booth. Blank: nothing, for what is all of one colour. */
enum class Printed : uint8_t { Can, Bottle, Bag, Bar, Carton, Header, Key, Screen, Card, Notice, Blank, Decal, Speaker, Prices };
struct SheetPlace { double x0, y0, x1, y1; }; // in parts of the sheet, from its upper left corner
int PrintsOf(Printed what);
/** Where the k-th of them is (any k: they come round again), a little within its edges. */
SheetPlace PrintedAt(Printed what, int k = 0);
constexpr int kSignCols = 2, kSignRows = 12;
constexpr double kSignAspect = 6; // a name is six times as long as it is high
constexpr int kInlayCols = 4, kInlayRows = 2;
/** The four pictures in the floor of the way round come first, in the order of the ages. */
constexpr int kInlayLeaf = 4, kInlayBolt = 5, kInlayStripe = 6, kInlayRing = 7;
constexpr int kPosterCols = 4, kPosterRows = 3;
/** Cells of the sheets of Level 6. */
constexpr int kCrownCols = 4, kCrownRows = 2;
constexpr int kCrownFull = 0, kCrownSparse = 1, kCrownFringe = 2, kCrownWire = 3 /* netting, for fences */, kCrownMaple = 4, kCrownFir = 5, kCrownTwigs = 6, kCrownIvy = 7;
constexpr int kPaneCols = 4, kPaneRows = 2;
constexpr int kPaneBare = 7; // nothing drawn before it
constexpr int kWayCols = 2, kWayRows = 9, kWayTwins = 16, kWaySwings = 17; // the names of the streets come first
constexpr double kWayAspect = 4;

/** Cells of the Paper sheet, and how large each one is as a whole (SheetMetres). */
constexpr int kSheetCols = 8, kSheetRows = 4;
constexpr int kSheetNotice = 0, kSheetNote = 1, kSheetCalendar = 2, kSheetPlan = 3, kSheetGroup = 4, kSheetDiploma = 5, kSheetHours = 6, kSheetPhoto = 7,
              kSheetNews = 8, kSheetSpread = 9, kSheetTorn = 10, kSheetTornTall = 11, kSheetBricks = 12, kSheetTiles = 13, kSheetPostcard = 14, kSheetLetter = 15,
              kSheetMenu = 16, kSheetMind = 17, kSheetNoRunning = 18, kSheetArrow = 19, kSheetWet = 20, kSheetMusic = 21, kSheetMap = 22, kSheetPlant = 23,
              kSheetMagazine = 24, kSheetShreds = 25, kSheetReceipt = 26, kSheetCard = 27, kSheetTag = 28, kSheetCrumpled = 29, kSheetRules = 30, kSheetDeep = 31;
double SheetMetres(int cell);

/**
 * What a vertex of moving water carries. UV0: how far each of two sets of ripples has come, over kRippleRepeat, so
 * that whole repeats may be taken off; colour: the way each runs times how high it is, from -1..1 to 0..1; UV1: how
 * light the walls round it are, and its colour (0 clear .. 1 black), each 0..1 times 0.9 and on top of a digit: together
 * the two digits say which way the tiles of the bed lie, in hundredths of a right angle. Its sun is that of any other floor.
 */
constexpr double kRippleRepeat = 2.4;
constexpr int kBedTurns = 100;

/** An axis-aligned collision box (core frame, metres; y up). */
struct Box { double x0 = 0, y0 = 0, z0 = 0, x1 = 0, y1 = 0, z1 = 0; };

struct Piece {
  std::array<Buffer, kSurfaces> surf;
  std::vector<Box> collision;
  bool Empty() const;
};

/** Where one light's lens vertices are in the buffer of the level's LensSurface (for runtime brightness). */
struct LensRef { int fixture = -1; uint32_t first = 0; uint32_t count = 0; };

struct RegionBuild {
  int region = -1;
  uint32_t version = 0;
  Piece main;                 // everything static
  Piece moving;               // the wall in gradual motion (offset by the game), if any
  int movingWall = -1;
  Surface lens = Surface::TrofferLens; // the level's LensSurface
  std::vector<LensRef> lenses; // into main.surf[lens], one per fixture of AllFixtures()
};

/** Build a region's meshes and collision from the world's current content. */
RegionBuild BuildRegion(const World& w, int region);
/**
 * Stand-in for the boundary walls the east (side 0) or south (side 1) neighbour owns (EdgeWalls):
 * shown by the game only while that neighbour is not built.
 */
Piece BuildEdge(const World& w, int region, int side);
/**
 * The leaf of Level 1's way out: apart from the region, so that the game can swing it. Its x and z count
 * from the hinge, which stands at (x, z). `swing`: the way it opens, into the wall, as a turn from +x
 * towards +z (1) or back (-1). `shut`: the doorway it fills until then, for collision (in the level,
 * not from the hinge).
 */
struct ExitLeaf { Piece piece; double x = 0, z = 0, swing = 0; Box shut; };
constexpr double kExitSwingDeg = 85;
ExitLeaf BuildExitLeaf(const World& w);
/** What the keypad beside it shows. */
enum class PadLamp : uint8_t { Locked, Wrong, Dead, Open };
struct PadLook {
  std::string typed;
  int pressed = -1;  // the key that is down (exitpad)
  int aimed = -1;    // the key one looks at: lit up
  PadLamp lamp = PadLamp::Locked;
};
/** The keypad, in the level's own coordinates: rebuilt whenever its look changes. */
Piece BuildExitPad(const World& w, const PadLook& look);
/** The outer shell on the map edge (four walls, owner -1): built once, never rebuilt. */
Piece BuildShell(const World& w);
/**
 * The corridor that leads out of Level 0 (Core/YRSeam.h): BuildShell leaves its mouth open. `mist`: what is seen past
 * the end of its walls; it glows by itself and has no texture.
 */
struct SeamBuild { Piece main; Buffer mist; std::vector<Fixture> lamps; };
SeamBuild BuildSeam(const World& w);
/** Vertical dimensions (m) shared with the game and the tests. */
constexpr double kHoleDepth = 1.6;
/** The highest step the player walks up (the character's MaxStepHeight). */
constexpr double kStepUp = 0.30;
/** The unseen lid in a hole: shallow enough to step back out of. */
constexpr double kLidTop = -0.22, kLidBottom = -0.34;
constexpr double kFloorDepth = 0.10, kCeilSlab = 0.05;
/** Height of the light a fixture of this region gives off: the troffer's lens, or the tube (m). */
double LampHeight(const World& w, int region);
/** Set the lens vertex colours from per-fixture brightness (0..1, one per AllFixtures entry). */
void SetLensBrightness(Buffer& lens, const std::vector<LensRef>& refs, const std::vector<float>& brightness);

/**
 * Where the light of a surface comes from, for its relief: along the surface, not out of it, and so long that a slope of
 * it (its normal n, a little off the surface's own) gets 1 + way . n times as much as the surface does. Kept as a share of kWayMost.
 */
constexpr double kWayMost = 3;
/**
 * Which way the pictures on a surface run, from its UV0: four numbers a vertex, the direction in which u grows, square to
 * the normal, and 1, or -1 where v grows against normal x that (a picture turned over). Relief is drawn along these.
 */
std::vector<float> Tangents(const Buffer& b);
/**
 * Sets faces that lie in the same place and look the same way a quarter of a millimetre apart, the smaller before the
 * larger, so that they do not flicker (YRSettle.cpp). For finished pieces, before their light is worked out. How many it moved.
 */
int Settle(Piece& p);
/** Convert a buffer to Unreal's frame: centimetres, (x, z, y) -> (X, Y, Z), winding reversed. */
Buffer EngineFrame(const Buffer& b);
/**
 * Bring texture coordinates close to 0. The engine keeps a procedural mesh's coordinates as 16 bit floats,
 * and those of a world hundreds of metres across are too large for that: the pattern on small things would
 * be pulled about. Each connected piece moves by whole repeats of its texture (UV0) and by whole
 * kMacroSteps (UV1, after which everything the materials make of it repeats), so nothing shows.
 */
constexpr double kMacroSteps = 25.0;
void NearUv(Buffer& b);
/** A piece of which some texture repeats too often for that (a papered wall of seventy metres) is taken apart into lengths. */
void CutUv(Buffer& b);
/** Collision box in Unreal's frame: centre and half extent (cm). */
void EngineBox(const Box& b, double centre[3], double half[3]);

} // namespace mesh
} // namespace yr
