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

/** How bright a light looks. */
inline double Tone(V3 l) { return l.x * .3 + l.y * .6 + l.z * .1; }

/** An upright prism over a convex outline. */
struct Block {
  plan::Poly p;
  double y0 = 0, y1 = 0;
  V3 tone{.5, .5, .5};   // what it throws back
  V3 shine{};            // and gives by itself (as bright as a white surface under that much light)
  bool clear = false;    // light goes through it: it only shines (a window)
  bool loose = false;    // a thing with gaps in it (shelves, a chair): what is inside gets some light all the same
  plan::P2 lean{}, from{}; // how much higher both its faces are for every metre from `from` in x and in z: the flights of a staircase
  double Higher(double x, double z) const { return lean.x * (x - from.x) + lean.z * (z - from.z); }
  Box3 Room() const;
};

/** A lamp: its tube goes from at - along to at + along; a window is as wide as that, and as high as at - over to at + over. */
struct Source {
  V3 at, along, over;
  double wide = .08;     // m from its middle to its rim, when it is neither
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
  double around = .8;    // of the light thrown back, how much meets the like again: white rooms fill with it, dark ones do not
  void Add(const Upright& u, V3 tone, bool loose = false);
  void Add(const plan::Poly& p, double y0, double y1, V3 tone, plan::P2 lean = {}, plan::P2 from = {});
  void Finish();

  /** For whoever asks about many places near each other: what could stand between a cubic metre of places and each lamp
      that reaches it, and what did the last time. One for each thread. */
  class Shafts {
    friend class Field;
    struct Shaft { int first = -1, count = 0, last = -1; };
    std::unordered_map<uint64_t, std::vector<Shaft>> at_;
    std::vector<int> blocks_;
  };
  /**
   * The light a surface at `p` facing `n` gets straight from lamps, in units of a white surface's brightness. `way`: added
   * to it, how much more a slope of the surface would get, for each direction it leans in (Tone, over what it leans by).
   * With `soft` shadows have the soft edges that large lamps give them. A lamp closer to the surface's plane
   * than `near` (m) counts as that far from it: the same light in all, spread wider.
   */
  V3 Direct(V3 p, V3 n, V3* way = nullptr, Shafts* soft = nullptr, double near = 0) const;
  /** Can one see from a to b? */
  bool Clear(V3 a, V3 b) const;
  /** What a ray meets before `far`: the block (-1: nothing), how far, and the face's normal. */
  int Ray(V3 o, V3 d, double* far, V3* n) const;
  /** Is that inside something? `loose`: inside a loose thing counts as well. */
  bool Within(V3 p, bool loose = true) const;
  /** Which share of the way from a to b one gets before something solid begins that hides the rest: 1 all of it. */
  double Until(V3 a, V3 b) const;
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
  Shafts::Shaft& ShaftFrom(V3 p, size_t cell, int nth, const Source& s, Shafts& all) const;
  /** How much of a lamp is to be seen from `p`, 0 to 1. `end`: only that half of its tube (-1, 1). */
  double Share(V3 p, const Source& s, int end, const Shafts& all, Shafts::Shaft& shaft, bool* inside) const;
  /** Does a block stand in the way? Not when it is a loose one that the way starts in. */
  bool Stops(const Block& b, V3 o, V3 d, double far, bool* inside) const {
    const double t = Meets(b, o, d, far, nullptr);
    if (t != 0 || !b.loose) return t >= 0;
    if (inside) *inside = true;
    return false;
  }
  friend class Probes;
};

/**
 * What stands behind the walls of a plan, as outlines for Field::Add. Where two walls meet in the corner of a room each
 * goes on behind the other: light finds the smallest gap. For the same reason a wall should be given from .1 m below its
 * floor to .1 m above its ceiling. The plan must outlive it.
 */
class Walls {
public:
  /** `stands`: which sides have a wall at all; without it, every one. */
  explicit Walls(const plan::Plan& m, const std::function<bool(const plan::Side&)>& stands = {});
  /** Behind side `k`, from `in` to `in + thick` (m) back from its face. */
  plan::Poly Of(size_t k, double in = 0, double thick = .1) const;

private:
  const plan::Plan& m_;
  struct Ends { double a = 0, b = 0; };
  std::vector<Ends> more_; // how much longer it is for every metre further back
};

/** The light in the air, in the six directions, on a lattice, and in narrow places on a finer one; worked out where it is asked for. One for each thread. */
class Probes {
public:
  static constexpr double kApart = 1.5, kApartUp = 1.15;
  explicit Probes(const Field& f) : field(f) {}
  const Field& field;
  int rays = 42;
  /** What a surface at `p` facing `n` gets from all that does not shine by itself. `way` as Field::Direct has it. */
  V3 At(V3 p, V3 n, V3* way = nullptr);
  /** Field::Direct with its soft shadows, for many places near each other. */
  V3 Direct(V3 p, V3 n, V3* way = nullptr) { return field.Direct(p, n, way, &shafts_); }
  /**
   * How much of the light in a room reaches a surface at `p` facing `n`: what is close by hides a part of the room, and
   * gives back no more than its own colour lets it. 1 out in the open, about .75 along the foot of a wall.
   */
  V3 Nook(V3 p, V3 n);
  /** All of it: straight from lamps, and what the room gives back and `more` besides (always the same), less in nooks.
      `lamps`: how much of it comes straight from them, 0 to 1. */
  V3 All(V3 p, V3 n, V3 more = {}, V3* way = nullptr, double* lamps = nullptr);
  size_t Count() const { return all_.size() + small_.size(); }

private:
  struct Probe { V3 side[6]; bool in = true; };
  std::unordered_map<uint64_t, Probe> all_, small_; // a third as far apart
  Field::Lit lit_;
  Field::Shafts shafts_;
  struct Close { int block; Box3 box; };
  std::unordered_map<uint64_t, std::vector<Close>> close_; // the blocks round every metre asked about
  struct Round { V3 light, way; };
  std::unordered_map<uint64_t, Round> round_; // what the room gives, for every hand's breadth
  std::unordered_map<uint64_t, uint16_t> open_; // above: asked; below: seen
  struct Own { V3 at; Probe probe; };
  std::unordered_map<uint64_t, std::vector<Own>> own_; // for places from where none of the lattice is to be seen: closets, corners
  /** What several of them give together: `w` how much each counted for, `seen` the share of those in question that could be seen. */
  struct Mix {
    V3 light, lean;
    double w = 0, seen = 0;
    void Add(const Probe& o, V3 n, double t);
  };
  static V3 Place(int i, int j, int k, bool fine) { const double by = fine ? kApart / 3 : kApart; return {i * by, (j + .4) * (fine ? kApartUp / 2 : kApartUp), k * by}; }
  const Probe& Get(int i, int j, int k, bool fine);
  /** The eight round `q`, for a surface at `p` facing `n`. */
  Mix Eight(V3 p, V3 n, V3 q, bool fine);
  const Probe& Beside(V3 q); // one made at `q`, or close to it and in sight
  void Fill(Probe& p, V3 at);
};

} // namespace glow
} // namespace yr
