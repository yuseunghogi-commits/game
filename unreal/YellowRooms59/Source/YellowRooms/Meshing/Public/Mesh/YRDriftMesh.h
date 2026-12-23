// What Level 0.5 looks like: the facets of its map (Core/YRDrift.h) with the light that was worked out for
// them. Nothing here is lit by the engine. A vertex carries, in Buffer::sun, what its surface sends to the eye
// where the texture is of average colour; the material multiplies the texture by it and lets the mist take
// its share (sun's fourth number: 1 for everything that stands in the mist).
//
// There is no collision in it either: one moves by drift::Walker, which knows the solids.
#pragma once

#include "Core/YRDrift.h"
#include "Mesh/YRRegionMesh.h"

namespace yr {
namespace mesh {

/** The map in cells, each drawn as one: which facets belong to which. */
struct DriftCells {
  static constexpr double kWide = 50, kHigh = 40; // m
  int nx = 1, ny = 1, nz = 1;
  drift::V3 from;
  std::vector<std::vector<int>> facets; // by cell, numbers into Map::facets
  int Count() const { return nx * ny * nz; }
  drift::Box3 BoxOf(int cell) const;
  /** How far a point is from a cell; 0 inside. */
  double Gap(int cell, drift::V3 p) const;
};
DriftCells CellsOf(const drift::Map& m);

/** How a texture's average colour comes out (linear). The light is divided by it, so that textures bring only their pattern. */
drift::V3 TextureMean(Surface s);
/** What a look is drawn with. */
Surface DrawnWith(drift::Look look);

/** Everything in one cell that never moves. The light must have been worked out. */
Piece BuildDriftCell(const drift::Map& m, const DriftCells& cells, int cell);
/** A picture's shards, wherever they are now (Picture::set). */
Piece BuildDriftPicture(const drift::Map& m, int picture);
/** The sheets of paper adrift within sight of a point, at a time (s). */
Buffer BuildDriftSheets(const drift::Map& m, drift::V3 eye, double within, double time);
/** A ball round the eye, seen from inside, for the mist where nothing stands in it. Its radius is 1. */
Buffer BuildDriftSky();

} // namespace mesh
} // namespace yr
