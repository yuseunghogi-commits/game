// What grows: trees from their roots to their leaves, bushes, creepers, grass, and what stands in pots. Trees are wood first, a
// trunk that forks and forks again, with sprays of leaves on its last forks; what one comes close to indoors is made leaf by leaf.
// Shared by the meshers of the levels that have any. Private to the meshing module.
#pragma once

#include "YRPlanMeshParts.h"

#include <functional>

namespace yr {
namespace mesh {
namespace parts {

/** A colour made lighter or darker. */
Tint Toned(Tint t, double k);

/** What is cut out has a face to each side. Where the light is worked out beforehand its material shows both sides by itself: one face then. */
enum class Faces { Both, One };

/** A trunk or a limb with bark on it, in one skin, `r` thick at each point of its way. `roots`: by how much it stands out in lobes at its
    first point (a share of `r`), going in again within a third of a metre. */
void Stem(Piece& p, Tint t, const std::vector<V3>& way, const std::vector<double>& r, int sides, double roots = 0, double phase = 0);

/** A sheet of leaves from one of the two sheets: which, its cell, and how many cells there are. */
struct Foliate { Surface s; int cell, cols, rows; };
Foliate OfCrown(int cell);
Foliate OfFoliage(int cell);

/** Leaves on a sheet that starts at `foot` and grows along `way`, `size` long and wide, facing more or less `face` and hanging by its own
    weight (`hang`, about radians). It takes its light as part of the round thing it belongs to: `from` points out of that. */
void Spray(Piece& p, const Foliate& of, V3 foot, V3 way, V3 face, double size, double hang, Tint t, V3 from, Faces faces = Faces::Both);

/** One large leaf or frond (kFrondBroad and the others), `l` long: it starts along `way` with its upper side towards `up`, bends over by
    `hang` on its way to its tip, is folded up by `fold` along its middle and turned by `twist` from foot to tip. */
struct Blade { int cell; double l, hang, fold, twist; };
void Frond(Piece& p, V3 foot, V3 way, V3 up, const Blade& q, Tint t, Faces faces = Faces::Both);

// ------------------------------------------------------------------ out of doors
struct Growing {
  enum class Kind { Elm, Maple, Fir, Bare, Fig } kind = Kind::Elm;
  double high = 8, thick = .19;     // m: how high it is, and its trunk's radius
  double low = .30, wide = .30;     // of its height: where its crown starts, and how far that reaches
  Tint bark{.5f, .45f, .38f}, leaf{.6f, .7f, .45f};
  uint32_t look = 1;
};
/** A tree standing in `b`, whose foot is a little below what it stands on. */
void Tree(Piece& p, const Base& b, const Growing& g, Faces faces = Faces::Both);
/** A clipped hedge that has not been clipped for a while: from b along x, `l` long. Two that go on in one line fit together. */
void Hedgerow(Piece& p, const Base& b, double l, double high, double thick, Tint t, uint32_t look);
/** A bush with many stems, w x d x h; dark inside where one cannot see how it goes on. */
void Shrub(Piece& p, const Base& b, double w, double d, double h, Tint t, uint32_t look);
/** A tuft of something thin: `of` drawn from its foot up, `n` sheets round it that lean out. */
void Tuft(Piece& p, const Foliate& of, V3 at, double high, int n, double lean, Tint t, Rng& r, Faces faces = Faces::Both);

/** Ivy that has climbed a wall. `b`: at its foot, x along the wall, z away from it. It keeps to `half` on each side and `high` up,
    and to where `may` lets it. */
void Climbing(Piece& p, const Base& b, double half, double high, Tint t, uint32_t look, const std::function<bool(double, double)>& may);
/** A few dry leaves, flat on what lies there. */
void Fallen(Piece& p, V3 at, double half, double turn, Tint t);
/** A heap of them where the wind has swept them together, `high` in its middle. */
void Drift(Piece& p, V3 at, double half, double high, double turn, Tint t);
/** Many of either, one over another: each sheet lies as low as it can without being at the height of one it covers.
    `seat`: 0 to 3, another one for what lies in the next chunk. */
class Leaffall {
 public:
  Leaffall(Piece& p, int seat = 0) : p_(p), seat_(.00035 * seat) {}
  void Lay(V3 at, double half, double turn, Tint t) { if (Rise(at, half * 1.42)) Fallen(p_, at, half, turn, t); }
  void Sweep(V3 at, double half, double high, double turn, Tint t) { if (Rise(at, half * 1.42)) Drift(p_, at, half, high, turn, t); }

 private:
  struct Lain { double x, z, r; int level; };
  bool Rise(V3& at, double r); // false: enough of them lie there
  Piece& p_;
  double seat_;
  std::vector<Lain> lain_;
};

// ------------------------------------------------------------------ indoors
enum class Potted { Broad, Palm, Fern, Sword, Strap, Fig };
enum class Health { Fresh, Tired, Dead, Wild };
/** A plant that stands in earth at `at`, about `high` high. The same `look` is the same plant in whatever health. */
void HousePlant(Piece& p, V3 at, double high, Potted kind, Health health, Tint t, uint32_t look, Faces faces = Faces::Both);
/** Ivy that hangs from an edge at `top`, `half` to each side along `along`, in front of what is behind it (`out` points away from that). */
void Hanging(Piece& p, V3 top, V3 along, V3 out, double half, double down, bool free, Tint t, uint32_t look, Faces faces = Faces::Both);

} // namespace parts
} // namespace mesh
} // namespace yr
