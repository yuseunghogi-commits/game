// The light of the later levels (8 and on), worked out before it is drawn: the engine lights nothing there, so
// neither the number of lamps nor their shadows cost a frame anything. As in Level 0.5 (YRDriftLight.h), but for rooms
// with walls at any angle, on several storeys, and a part of the level at a time.
//
//   lamps and shining walls ---> Field::Direct (with shadows), for each corner of a mesh
//   and what that throws back -> Probes (a lattice in the air), for each corner as well
//
// What stops the light is simple: upright prisms (walls, floors, large things), not the meshes themselves.
#pragma once

#include "Core/YRDrift.h"
#include "Core/YRFoot.h"
#include "Core/YRPlan.h"

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace yr {
namespace glow {

using drift::Box3;
using drift::V3;

/** An upright prism over a convex outline. */
struct Block {
  plan::Poly p;
  double y0 = 0, y1 = 0;
  V3 tone{.5, .5, .5};   // what it throws back
  V3 shine{};            // and gives by itself (as bright as a white surface under that much light)
  bool clear = false;    // light goes through it: it only shines (a window)
};

/** A lamp: its tube goes from at - along to at + along. */
struct Source {
  V3 at, along;
  V3 power;              // candela, by colour, straight ahead
  double reach = 12;     // m
  V3 face{0, -1, 0};     // where it shines to; {} for all round
  double round = .25;    // the share it gives in every direction
};

class Field {
public:
  std::vector<Block> blocks;
  std::vector<Source> lamps;
  V3 sky{};              // what comes from where there is nothing
  V3 sun{}, sunFrom{0, 1, 0}; // and from one direction, square to it
  double faint = .05;    // what one lamp gives less than this is left out
  double again = 1.3;    // what the light thrown back more than once adds
  void Add(const Upright& u, V3 tone);
  void Add(const plan::Poly& p, double y0, double y1, V3 tone);
  void Finish();

  /** The light a surface at `p` facing `n` gets straight from lamps, in units of a white surface's brightness. */
  V3 Direct(V3 p, V3 n) const;
  /** Can one see from a to b? */
  bool Clear(V3 a, V3 b) const;
  /** What a ray meets before `far`: the block (-1: nothing), how far, and the face's normal. */
  int Ray(V3 o, V3 d, double* far, V3* n) const;
  bool Within(V3 p) const;
  /** What comes back along a ray. */
  using Lit = std::unordered_map<uint64_t, V3>;
  V3 Seen(V3 o, V3 d, double far, Lit* known = nullptr) const;

private:
  static constexpr double kCell = 4.0;
  drift::Tree tree_;
  int nx_ = 0, nz_ = 0;
  double x0_ = 0, z0_ = 0;
  std::vector<int> first_, items_;
  void Chop();
  double Meets(const Block& b, V3 o, V3 d, double far, V3* n) const;
};

/** The light in the air, in the six directions, on a lattice; worked out where it is asked for. One for each thread. */
class Probes {
public:
  static constexpr double kApart = 1.5, kApartUp = 1.15;
  explicit Probes(const Field& f) : field(f) {}
  const Field& field;
  int rays = 42;
  /** What a surface at `p` facing `n` gets from all that does not shine by itself. */
  V3 At(V3 p, V3 n);
  size_t Count() const { return all_.size(); }

private:
  struct Probe { V3 side[6]; bool in = true; };
  std::unordered_map<uint64_t, Probe> all_;
  Field::Lit lit_;
  std::unordered_map<uint64_t, uint16_t> open_; // above: asked; below: seen
  const Probe& Get(int i, int j, int k);
};

} // namespace glow
} // namespace yr
