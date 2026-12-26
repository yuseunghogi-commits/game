// Engine-independent generator of Yellow Rooms' source art: tileable textures (PNG) and the
// fluorescent sounds (WAV). The patterns are the browser prototype's (src/yellowrooms/textures.ts),
// all original: a faded striped wallpaper with a small repeating motif, a tight loop-pile carpet,
// fissured mineral-fibre ceiling tiles and a prismatic troffer lens.
//
// Output goes to Content/SourceArt; Content/Python/yr_setup.py imports it into the editor.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace yrart {

struct Image {
  int w = 0, h = 0, channels = 3; // 8-bit, sRGB unless `linear`
  bool linear = false;
  std::vector<uint8_t> px;
  std::vector<float> mm, rough; // of a surface drawn for its relief (YRRelief.h): height and roughness, else empty
  std::vector<uint8_t> nrm, lie; // of a sheet of leaves drawn for its relief: how each faces; open sky, roughness and thinness. 3 channels each, else empty
  uint8_t At(int x, int y, int c) const { return px[(static_cast<size_t>(y) * w + x) * channels + c]; }
};

struct Sound {
  int rate = 48000;
  std::vector<int16_t> samples; // mono
  bool loop = false;
};

// texture sizes and their repeat in metres (must match yr::mesh::RepeatMetres)
constexpr double kWallpaperRepeat = 1.0;
constexpr double kCarpetRepeat = 0.8;
constexpr double kCeilingRepeat = 0.6;
constexpr double kMacroRepeat = 4.0;
constexpr double kFloorRepeat = 2.0;
constexpr double kConcreteRepeat = 2.4; // walls and slab: two form panels
constexpr double kMetalRepeat = 1.5;
constexpr double kTimberRepeat = 1.12;  // eight boards
constexpr double kBlockRepeat = 1.6;    // four blocks by eight courses
constexpr double kDustRepeat = 1.5;
constexpr double kPeelRepeat = 3.6;
constexpr double kBareRepeat = kPeelRepeat / 2; // it lies under the paint in the same frame, twice as often
constexpr double kBrickRepeat = 1.2;    // five bricks by sixteen courses
constexpr double kWrapRepeat = 1.6;
constexpr double kRustRepeat = 1.0;
constexpr double kBellRepeat = 0.6;     // four rows of sprigs
constexpr double kWovenRepeat = 1.0;
constexpr double kPanelRepeat = 0.95;   // two panels, as high as the panelling
constexpr double kWoodRepeat = 1.2;
constexpr double kParquetRepeat = 1.0;
constexpr double kPlasterRepeat = 2.0;
constexpr double kTileRepeat = 0.8;     // eight by eight
constexpr double kClothRepeat = 0.4;
constexpr double kFloorTileRepeat = 0.8; // four by four
constexpr double kLouvreRepeat = 0.5;   // ten slats
constexpr double kBooksRepeat = 1.2;    // four rows
constexpr double kGroundRepeat = 2.4;
constexpr double kTerrazzoRepeat = 1.2;  // two by two squares
constexpr double kPanelsRepeat = 1.2;    // two by two panels of the ceiling
constexpr double kMossRepeat = 1.2;
constexpr double kGoodsRepeat = 1.2;     // four rows
constexpr double kWaterRepeat = 1.0;
constexpr double kSidingRepeat = 1.2;    // eight boards
constexpr double kShingleRepeat = 1.2;   // eight courses of four
constexpr double kAsphaltRepeat = 2.4;
constexpr double kPavingRepeat = 1.2;    // two by two slabs
constexpr double kLawnRepeat = 1.6;
constexpr double kHedgeRepeat = 1.2;
constexpr double kBarkRepeat = 1.2;
constexpr double kPoolTileRepeat = 1.2; // twelve by twelve
constexpr double kMossBedRepeat = 2.3, kLimeRepeat = 2.4, kDrapeRepeat = 0.6;
constexpr double kMosaicRepeat = 0.6;   // twenty-four by twenty-four
constexpr double kWaterLightRepeat = 1 / .6; // yr_setup.py lays it (moving)
constexpr double kWetRepeat = 25.0;     // used by the material (yr_setup.py), not the mesher

Image Wallpaper();   // 1024 px per kWallpaperRepeat
Image Carpet();      // 1024 px per kCarpetRepeat
Image CeilingTile(); // 512 px per tile (0.6 m), no grid (the tees are geometry)
Image Lens();        // 128 x 256 px, u across the short side, v along the long side
Image Macro();       // 256 px, linear; R, G, B = three independent low-frequency fields

// Level 1 (original too): a worn concrete car park and warehouse
Image ConcreteFloor();   // 1024 px per kFloorRepeat
Image RoadPaint();       // the same floor under a worn white line
Image ConcreteWall();    // 1024 px per kConcreteRepeat: form panels, tie holes, streaks
Image ConcreteCeiling(); // 512 px per kConcreteRepeat: board marks
Image ColumnMarks();     // 1024 px, linear: 8 x 4 characters (A-L, 0-9, blank, then the keypad's cross, hook and lamp); R = paint of the character
Image Metal();           // 256 px per kMetalRepeat: painted; the fourth channel: where rust comes through first (0) and last
Image Timber();          // 512 px per kTimberRepeat: boards along u
Image BlockWall();       // 1024 px per kBlockRepeat: painted blockwork
Image Stains();          // 1024 px: 4 x 4 marks that multiply what lies behind them (yr::mesh::kStainOil and the others)
Image CarDust();         // 512 px per kDustRepeat
Image Wet();             // 512 px per kWetRepeat, linear: where water gathers (R)

// Level 2 (original too): service tunnels
Image PeelPaint();       // 1024 px per kPeelRepeat: old gloss paint, crazed; the fourth channel: which plates of it fall first (0) and last
Image BarePlaster();     // 1024 px per kBareRepeat: what is under it
Image BrickWall();       // 1024 px per kBrickRepeat
Image PipeWrap();        // 512 px per kWrapRepeat: painted canvas, wound round (u along the pipe)
Image RustMetal();       // 512 px per kRustRepeat

// Level 3 (original too): an inn. All but the pictures are pale and take the colour they are given
Image BellPaper();       // 1024 px per kBellRepeat: wallpaper, a sprig of bell flowers
Image WovenCarpet();     // 1024 px per kWovenRepeat: a net with rosettes
Image Panelling();       // 1024 px per kPanelRepeat
Image Wood();            // 1024 px per kWoodRepeat: polished, the grain along u
Image Parquet();         // 1024 px per kParquetRepeat: herringbone
Image Plaster();         // 512 px per kPlasterRepeat: smooth and painted
Image Tile();            // 1024 px per kTileRepeat: glazed, 10 cm
Image Cloth();           // 512 px per kClothRepeat
Image Pictures();        // 1024 x 768 px: twelve pictures, 4 x 3

// Level 4 (original too): a school
Image FloorTile();       // 1024 px per kFloorTileRepeat: cement tiles with a pattern
Image Louvre();          // 512 px per kLouvreRepeat: slats along u; pale, takes the colour it is given
Image Books();           // 1024 px per kBooksRepeat: spines, four rows of 0.3 m, each standing on the lower edge of its row
Image Ground();          // 1024 px per kGroundRepeat: trodden earth, stones, twigs
Image ChalkSheet();      // 1024 px, linear: 4 x 4 drawings (yr::mesh::kChalkDay and the others); R = how much chalk
Image WindowHaze();      // 256 px, one pane

// Level 5 (original too): a shopping centre in four ages
Image Terrazzo();        // 1024 px per kTerrazzoRepeat: pale, takes the colour it is given
Image Panels();          // 1024 px per kPanelsRepeat: a hung ceiling with its grid
Image Moss();            // 1024 px per kMossRepeat, with a fourth channel: where it grows first
Image Foliage();         // 1024 px, with a fourth channel (cover): 4 x 2 plants and below them 8 x 2 single leaves (yr::mesh::kLeafIvy and the others)
Image Goods();           // 1024 px per kGoodsRepeat: what stands on shelves, four rows of 0.3 m
Image Displays();        // 2048 x 1024 px: wrappers of what machines sell, the fronts of the machines, what hangs in a ticket booth (PrintedAt in YRRegionMesh.h)
Image SignBoxes();       // 1024 px: 2 x 12 names of shops
Image Inlays();          // 1024 x 512 px, linear: 4 x 2 figures in the floor (yr::mesh::kInlayLeaf and the others); R = how much metal
Image Posters();         // 1024 x 1020 px: 4 x 3
Image Water();           // 512 px per kWaterRepeat
const char* ShopName(int k); // what the k-th sign says

// Level 6 (original too): streets of houses at night
Image Siding();          // 1024 px per kSidingRepeat: lapped boards along u; pale, takes the colour it is given
Image Shingle();         // 1024 px per kShingleRepeat: v runs down the roof
Image Asphalt();         // 1024 px per kAsphaltRepeat
Image Paving();          // 1024 px per kPavingRepeat
Image Lawn();            // 1024 px per kLawnRepeat, from above
Image Hedge();           // 1024 px per kHedgeRepeat
Image Bark();            // 1024 px per kBarkRepeat: of an old tree, its furrows along u
Image Crown();           // 1024 x 512 px, with a fourth channel (cover): 4 x 2 sprays, twigs and nettings (yr::mesh::kCrownFull and the others)
Image Panes();           // 1024 x 512 px: 4 x 2 windows from outside, the last one bare glass
Image Waysigns();        // 1024 x 1152 px: 2 x 9, sixteen names of streets, two houses and an arrow, swings and an arrow
const char* StreetName(int k); // what the k-th board says

// Level 7 (original too): baths
Image PoolTile();        // 1024 px per kPoolTileRepeat: glazed, 10 cm; pale, takes the colour it is given
Image Mosaic();          // 1024 px per kMosaicRepeat: the same in little, 2.5 cm
Image WaterLight();      // 512 px per kWaterLightRepeat, linear: the light that ripples throw (R); a quarter is as much as without them
// Level 13 (original too): yards of windows
Image MossBed();         // 1024 px per kMossBedRepeat: ground with nothing but moss
Image LimeWall();        // 1024 px per kLimeRepeat: whitewashed concrete
Image Drape();           // 512 px per kDrapeRepeat: coarse linen; pale, takes the colour it is given

Sound HumLoop();     // 4 s seamless loop: ballast hum and tube buzz
Sound FlickerBuzz(); // short one-shot: a tube stuttering
Sound GarageLoop();  // 8 s seamless loop: far-off ventilation in a large hall
Sound Drip();        // one drop into a puddle, with the hall answering
Sound ExitKey();     // a key of the pad beside the way out
Sound ExitDenied();  // the wrong number
Sound ExitOpen();    // the right one: the bolt, then old hinges
Sound PipeLoop();    // 8 s seamless loop: machines that never quite stopped, and what still runs in the pipes
Sound MagnetLoop();  // 4 s seamless loop: the magnet that holds the iron door
Sound PipeKnock();   // one-shot: a pipe knocking somewhere, twice or three times
Sound TubeTurn();    // one-shot: a tube turned in its holder, glass and tin
Sound IronDoor();    // one-shot: the magnet lets go and the iron door gives way

Sound InnWaltz();    // 30 s seamless loop: what the inn's phonographs play, written for this game
Sound InnLoop();     // 8 s seamless loop: the house at night
Sound InnTidy();     // one-shot: something small put back
Sound InnSwitch();   // one-shot: a lamp's little chain
Sound InnLever();    // one-shot: the lever, and what it moves far away
Sound InnBolt();     // one-shot: the bolt of the way out

Sound SchoolLoop();     // 8 s seamless loop: corridors in the late afternoon
Sound SchoolChildren(); // 16 s seamless loop: a playground behind many walls
Sound SchoolOrgan();    // 36 s seamless loop: what the reed organ plays, written for this game
Sound SchoolBell();     // one-shot: lessons are over
Sound SchoolStrike();   // one-shot: one dull stroke of the clock
Sound SchoolWheel();    // one-shot: a hand wheel turned once
Sound SchoolDoors();    // one-shot: the two shutters of the way out

Sound MallMusic();   // 41.7 s seamless loop: what comes from the loudspeakers, written for this game; the game plays it slower with every age
Sound MallLoop();    // 8 s seamless loop: air from many grilles
Sound MallRuin();    // 16 s seamless loop: wind through torn roofs, water, two birds
Sound MallTurn();    // one-shot: the light goes and comes back, a year or thirty later
Sound MallHandle();  // one-shot: a handle turned, and what runs from it through the walls
Sound MallStuck();   // one-shot: the same handle when rust holds it
Sound MallBolt();    // one-shot: a long bolt drawn out of the floor
Sound MallGate();    // one-shot: the two leaves of the gate

Sound NightLoop();   // 16 s seamless loop: a night with crickets and a road that is not there
Sound MusicBox();    // 30 s seamless loop: a musical box, written for this game
Sound BoxFlag();     // one-shot: a letter box's flag goes up or down
Sound DoorRattle();  // one-shot: a front door that is locked
Sound DoorKnock();   // one-shot: the same, heard inside another house
Sound HouseLatch();  // one-shot: a lock turned from inside, twice
Sound HouseDoor();   // one-shot: a front door opens

Sound PoolLoop();    // 16 s seamless loop: a hall of tiles
Sound LapLoop();     // 8 s seamless loop: small waves against an edge
Sound WadeA();       // one-shots: a leg drawn through water
Sound WadeB();
Sound WadeC();
Sound PoolDrop();    // one-shot: a drop from high up
Sound PoolUnder();   // one-shot: the water closes overhead
Sound CourtLoop();   // 16 s seamless loop: a yard where nothing moves
Sound CourtClimb();  // one-shot: through a curtain, over the sill and down
Sound CourtRail();   // one-shot: curtains drawn somewhere behind one

// ---- Level 0.5
constexpr double kPileRepeat = 0.8;
Image PileCarpet();   // 1024 px per kPileRepeat: cut pile, without a colour of its own
Sound DriftLoop();    // 16 s seamless loop: air in a very large place
Sound DriftLeap();    // one-shot: off the carpet, and away
Sound DriftLand();    // one-shot: both feet on carpet
Sound DriftWhole();   // one-shot: pieces that find their places
// Level 8
Sound StairLoop();    // 16 s seamless loop: the air of a very deep stairwell
Sound CanFallLoop();  // 4 s seamless loop: a tin can turning over in the air it falls through
Sound WindLoop();     // 16 s seamless loop: open air behind a door, and water far off
Sound StairStep();    // one-shot: a step on concrete, with the shaft's echo
Sound CanTake();      // one-shot: a can picked up
Sound CanLetGo();     // one-shot: let go of
Sound CanDown();      // one-shot: set down on concrete
Sound CanTing();      // one-shot: it touches a rail in passing
Sound CanLand();      // one-shot: it lands and rolls
Sound CanClang();     // one-shot: it is caught by a bent rail
Sound RingBreak();    // one-shot: the staircase comes to an end
// Level 9
constexpr double kMudRepeat = 2.5, kSeaRepeat = 5.0, kMudBankRepeat = 2.5, kRockRepeat = 1.5;
Image Mud();          // 1024 px per kMudRepeat: the bottom of a sea without its water; takes the colour it is given
Image MudBump();      // the same, linear: how it slopes (R right, G down, a half is level) and how high it stands (B)
Image SeaBump();      // 1024 px per kSeaRepeat, linear: how small waves slope
Image MudBank();      // 1024 px per kMudBankRepeat: the side of a channel, its beds level and its rills running down; takes the colour it is given
Image Rock();         // 1024 px per kRockRepeat: stone out of the sea, with barnacles; takes the colour it is given
Sound SeaLoop();      // 16 s seamless loop: a very wide place, wet and still
Sound TideLoop();     // 8 s seamless loop: water that runs into channels
Sound UnderLoop();    // 16 s seamless loop: air and machines out of a passage under the ground
Sound HornFar();      // one-shot: a ship's horn beyond the haze
Sound HullCreak();    // one-shot: a hull that has begun to lift
Sound Splash();       // one-shot: a step into water
Sound MudStepA();     // one-shots: a foot in mud, and out of it
Sound MudStepB();
Sound PlankStep();    // one-shot: a step on boards over nothing
Sound HullStep();     // one-shot: a step on an iron deck

// Level 10: a train that does not stop, and the station (YRAssetGenMetro.cpp)
Sound TrainLoop();    // 12 s seamless loop: a car under way, from inside
Sound TrainBrake();   // 6 s seamless loop: the blocks on the wheels
Sound StationLoop();  // 12 s seamless loop: a large station without anybody
Sound RailBeat();     // one-shot: two axles over a joint of the rails
Sound TrainDoors();   // one-shot: the doors of a car, air and all
Sound TrainChime();   // one-shot: three notes before they shut
Sound BrakeHandle();  // one-shot: the emergency brake, pulled
Sound LightsOut();    // one-shot: the lamps' current fails
Sound TileStep();     // one-shot: a step on a hard floor

// Level 11: an airport (YRAssetGenPort.cpp)
constexpr double kSlabRepeat = 2.4;
Image Slab();         // 1024 px per kSlabRepeat: pale polished stone in slabs of 60 cm; takes the colour it is given
Sound AirportLoop();  // 14 s seamless loop: a very large hall without anybody
Sound BeltLoop();     // 6 s seamless loop: a belt for baggage, running
Sound WalkLoop();     // 6 s seamless loop: a floor that carries people
Sound BeltStart();    // one-shot: all the belts begin to run
Sound ShutterUp();    // one-shot: a shutter goes up
Sound ReaderGood();   // one-shots: a tag was found, or none
Sound ReaderBad();
Sound CaseUp();       // one-shots: a case is taken, and set down
Sound CaseDown();
Sound FlapBrush();    // one-shot: rubber strips over something that comes through them
Sound TagTear();      // one-shot: a paper tag torn off
Sound CarpetStep();   // one-shot: a step on carpet

// Level 12: a museum (YRAssetGenMuseum.cpp)
constexpr double kDamaskRepeat = 1.2, kOilRepeat = 0.8;
Image Damask();       // 1024 px per kDamaskRepeat: silk with a pattern in its weave; takes the colour it is given
Image Oil();          // 1024 px per kOilRepeat: brushed paint, nearly white; what is painted comes with the mesh
Sound MuseumLoop();   // 16 s seamless loop: warm rooms behind rooms
Sound PictureTake();  // one-shots: a frame off its hooks, and on to others
Sound PictureHang();
Sound PaintThrough(); // one-shot: through a picture
Sound CanvasPaint();  // one-shot: a brush, when nobody is there
Sound FarShift();     // one-shot: far off, something heavy moves
Sound BoardCreak();   // one-shot: a board of the floor

// The creatures (YRAssetGenBeast.cpp)
constexpr double kSkinRepeat = 0.16, kHairRepeat = 0.10;
Image Skin();         // 1024 px per kSkinRepeat: skin, close to; takes the colour it is given
Image Mane();         // 512 px per kHairRepeat: hair lying along v; takes the colour it is given
Sound HoundGrowl();   // one-shots, all of them
Sound HoundBark();
Sound BeastPant();    // breath in and out of a wide mouth
Sound ClawStep();     // one paw set down
Sound SoleStep();     // one foot set down on a hard floor
Sound StealerMumble(); // somebody talking to themselves; there is not a word in it
Sound StealerShed();  // it comes out of its skin
Sound BeastShriek();
Sound SmilerGrin();   // a breath let in through teeth
Sound BodyThump();    // a shove with both hands
Sound WretchMoan();   // a throat that has forgotten what it was for
Sound WallScratch();  // nails on the other side of a wall, and a crack
Sound PartyHorn();    // a paper horn, a little out of tune
Sound RiseSplash();   // somebody sits up out of shallow water
Sound ClumpSkitter(); // many hands and feet, set down quickly
Sound MothFlutter();  // wings as large as hands
Sound Blackout();     // caught: the heart goes on, slower and slower, and at last a breath is drawn

// For all the later levels (original too)
Image Papers();          // 2048 x 1024 px, with a fourth channel (cover): 8 x 4 things of paper and gaps in walls (yr::mesh::kSheetNotice and the others)

std::vector<uint8_t> EncodePng(const Image& img);
std::vector<uint8_t> EncodeWav(const Sound& s);

/** Decoder for exactly what EncodePng writes (stored deflate), with CRC and Adler checks. */
bool DecodeOwnPng(const std::vector<uint8_t>& bytes, Image& out);
uint32_t Crc32(const uint8_t* p, size_t n, uint32_t crc = 0);
uint32_t Adler32(const uint8_t* p, size_t n);

} // namespace yrart
