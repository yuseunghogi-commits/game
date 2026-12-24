// Clothes nobody is in: on a hook by the loop in their collar, or on a hanger. They fall in folds, open in front, and
// their sleeves hang beside them.
// Private to the meshing module.
#pragma once

#include "YRPlanMeshParts.h"

namespace yr {
namespace mesh {
namespace parts {

enum class Worn : uint8_t { Coat, Jacket, Shirt, Top, Dress };
/** What hangs from `b` (the end of a hook, or the middle of a hanger), z out towards whoever looks at it: `l` long, `size` 1 for
    a grown person, its back `back` behind that (a wall, a board). Coats and jackets hang by their loop, the others on a hanger. */
void Hangs(Piece& p, const Base& b, Worn what, double l, double size, double back, Tint t, Rng& r);
/** One of a row on a rail, seen from its side and its front: `b` in the middle of the rail, x along it. */
void OnRail(Piece& p, const Base& b, double l, bool sleeves, Tint t, double tone, Rng& r);
/** One sleeve from its shoulder to its cuff. */
void Sleeve(Writer& w, const Base& b, V3 from, V3 to, double wide, double deep, double bend, Rng& r, int sides = 8);
/** A pair of shoes side by side, `l` long: `b` on the floor between them, their toes towards z. */
void Shoes(Piece& p, const Base& b, double l, bool leather, Tint t, double tone, Rng& r);

/** A full sack lying on its side, half a metre long and `high`, its sewn end towards z and its tied neck towards -z. */
void Sack(Writer& w, const Base& b, double high, Rng& r);
/** Somebody of stone or bronze under a thin cloth that falls over head and shoulders to the ground, so that nobody can say who:
    y up from the soles, looking towards -z, `s` 1 for a grown person of 1.84 m. `from` above 0: only from there up, a bust, closed below by a round foot up to .05 lower. */
void Veiled(Writer& w, const Base& b, double s, double from, Rng& r);

/** A strip `half` wide to each side of a path in the frame, its good side towards `out`: webbing, a paper tag. */
void Strip(Writer& w, const Base& b, const std::vector<V3>& path, const std::vector<V3>& out, double half, double thick);
/** A soft bag with a zip and two straps, lying on the floor: x along it, y up. */
struct Holdall {
  double half, high, thick; // half its length, its height, half its width
  double turn = 0;          // which creases it has
  void Put(Piece& p, const Base& b, Tint t, Tint trim, bool tag) const;
  /** On its skin or `lift` above it: `a` round it from its top, `along` from its middle. */
  V3 Skin(double a, double along, double lift) const;
};

} // namespace parts
} // namespace mesh
} // namespace yr
