// What the shut shops of Level 5 show in their windows: clothes on forms, shoes, books, toys, cakes, crockery, records and what
// a room is furnished with, all of it as large as it is, in a shallow box let into the wall. The same things stand there in
// every age, as long as they do.
// Private to the meshing module.
#pragma once

#include "YRPlanMeshParts.h"

namespace yr {
namespace mesh {
namespace parts {

inline Tint Near(Tint t, double by) { const auto c = [&](float v) { return static_cast<float>(std::min(1.0, v * by)); }; return {c(t.r), c(t.g), c(t.b)}; }
inline Tint Blend(Tint a, Tint b, double k) { const auto c = [&](float x, float y) { return static_cast<float>(x + (y - x) * k); }; return {c(a.r, b.r), c(a.g, b.g), c(a.b, b.b)}; }
/** The same paint in another age of the mall: greyer, darker, at last greenish. */
inline Tint Aged(Tint t, int age, double more = 0) {
  constexpr double grey[4] = {0, .10, .34, .46}, dark[4] = {1, .93, .74, .66};
  const float m = (t.r + t.g + t.b) / 3;
  const Tint dirt = age == 3 ? Tint{m * .88f, m * .98f, m * .76f} : Tint{m * 1.05f, m * .98f, m * .84f};
  return Near(Blend(t, dirt, std::min(1.0, grey[age] + more)), dark[age] * (1 - .3 * more));
}

enum class Wares : int { Fashion, Shoes, Room, Books, Toys, Cakes, Crockery, Records, Count };
/** What a shop of that name sells (mall::Sign::name). */
Wares WaresOf(int name);

/** A window: `b` on the face of the wall below its middle, on the floor of the way: x along it, y up, z out of the wall. */
struct Vitrine {
  Base b;
  double x0 = -1, x1 = 1, floor = .4, head = 2.58; // what is seen of its inside
  double back = -.27, glass = .11;                 // z of the wall behind the goods, and of the pane
  int age = 0;
  uint32_t look = 0;
  Tint frame{.6f, .6f, .6f};
};
/** Its walls, its floor and all that is in it. */
void FillWindow(Piece& p, const Vitrine& s, Wares what);
/** The way in beside it, from x0 to x1 and `high`: a glazed door, shut, its blind let down. */
void ShopDoor(Piece& p, const Vitrine& s, double x0, double x1, double high);

} // namespace parts
} // namespace mesh
} // namespace yr
