// Level 9, a sea without its water (Core/YRSea.h): its shapes with their daylight in them, and the level itself as the
// game runs it.
#pragma once

#include "Core/YRSea.h"
#include "Mesh/YRStage.h"

#include <memory>

namespace yr {
namespace mesh {

constexpr double kSeaChunk = 40;          // m
constexpr int kSeaAcross = 15;            // chunks along a side
constexpr int kSeaDetail = 3;             // how finely the ground is drawn: 0 every half metre, 2 the coarsest

/** A white day: light from all of the sky, a little more from where the sun is behind it. Nothing here is a lamp. */
struct Daylight {
  std::vector<float> top;                 // the ground, or what stands on it, every half metre
  drift::V3 sky{41, 43, 45}, sun{21, 19.5, 16.5}, from{.46, .60, .655}; // `from`: towards the sun, one long
  void Take(const sea::Level& l);
  double Top(double x, double z) const;
  /** On a surface at `p` that faces `n`; `led` as glow::Field::Direct's `way`. */
  drift::V3 At(drift::V3 p, drift::V3 n, drift::V3* led = nullptr) const;
};
/** The light into every corner of a piece. */
void Daylit(Piece& p, const Daylight& day, double longest = 1.4);

Piece BuildSeaGround(const sea::Level& l, const Daylight& day, int chunk, int detail);
/** All that stands in a chunk and stays where it is. */
Piece BuildSeaThings(const sea::Level& l, const Daylight& day, int chunk);
/** The footprints in it; `washed`: those the water has been over are gone. */
Piece BuildSeaPrints(const sea::Level& l, const Daylight& day, int chunk, bool washed);
bool AnySeaPrints(const sea::Level& l, int chunk);
/** Some prints, `from` up to `to`. */
Piece BuildPrints(const sea::Level& l, const Daylight& day, const std::vector<sea::Print>& all, size_t from, size_t to);
/** As much open water as a chunk is large, at height 0. */
Piece BuildSeaWater();
Piece BuildSeaSky();
/** A barge about the middle of its underside, along x. */
Piece BuildSeaBarge(const sea::Crossing& c, const Daylight& day);
/** A ship about the foot of its keel, its bow along x. `backed`: somebody has walked into its side. */
Piece BuildSeaShip(const sea::Ship& s, const Daylight& day);
constexpr uint32_t kHulls = 6;
/** The same without its light, on an even keel: its bow along +x. */
Piece BuildHull(uint32_t look, double size);
constexpr double kSeaEye = 200;           // m: nothing further off is seen

} // namespace mesh

namespace stage { std::unique_ptr<Stage> MakeSea(); }
} // namespace yr
