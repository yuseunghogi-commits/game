// The surfaces of the game in full: colour, relief and shine, drawn at 2K or 4K. These are far too large to be handed about
// with the project (more than a gigabyte), so the project draws them itself, once, on the computer it is set up on:
// Content/Python/yr_setup.py calls UYRArtTools, which calls SurfaceFiles for each of the list below.
#pragma once

#include "YRAssetGen.h"

namespace yrart {

struct SurfaceArt {
  const char* name;    // T_YR<name>, as in Content/SourceArt
  Image (*draw)();
  double metres;       // the side of a tile
  double bend;         // how strongly its relief turns the light: 1 = as it is
};
/** Every surface that repeats, in the order of the levels. */
const std::vector<SurfaceArt>& Surfaces();
/** The sheets of leaves, which are cut out and do not repeat: they say themselves how each leaf faces. `metres` is 0. */
const std::vector<SurfaceArt>& Sheets();
/** Both, one after the other: all that is drawn on the user's computer. */
const std::vector<SurfaceArt>& Fine();

/** Side of the tile in texels: 2048, or 4096 where a tile is so large that 2K would be coarse, and for a sheet. `most` caps it. */
int SurfaceSize(const SurfaceArt& s, int most);

struct SurfaceMaps {
  Image colour; // sRGB, 3 or 4 channels, as the usual one
  Image normal; // linear: x to the right (+u), y down the picture (+v), as Direct3D and Unreal have it
  Image lie;    // linear: R = open sky (1 none of it hidden), G = roughness, B = height from the lowest to the highest; of a leaf, how thin it is
};
SurfaceMaps DrawSurface(const SurfaceArt& s, int size);

/** What a surface without maps of its own gets: flat; open, `rough`, half high. */
Image FlatNormal();
Image FlatLie();

/** Number `k` of Fine() as three picture files: T_YR<name>.png, _N.png and _S.png. Safe to call from several threads. */
struct SurfaceFile { std::string name; std::vector<uint8_t> bytes; };
std::vector<SurfaceFile> SurfaceFiles(int k, int most = 4096);

} // namespace yrart
