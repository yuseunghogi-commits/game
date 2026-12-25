// Where one pays: the till that stands on the counters of Level 5's shops, and the checkouts of its supermarket, with a
// belt, a pane to draw things over, somewhere to pack them, and the number of the lane on a lamp over it.
// Private to the meshing module.
#pragma once

#include "YRPlanMeshParts.h"

namespace yr {
namespace mesh {
namespace parts {

/** A till, `q` on the board it stands on: its keys look along -z, its little window for who pays the other way. */
void CashRegister(Piece& p, const Base& q, int age);

/** A checkout, `b` in its middle on the floor: the belt runs along z, who pays walks past on its -x side, who takes the money
    is at +x. `u`, `v`: half its width and its length. */
struct Checkout {
  Base b;
  double u = .4, v = .85, h = .95;
  int number = 1;           // of the lane
  Tint trim{.3f, .4f, .3f}; // of the mall just here
  int age = 0;              // 0 looked after to 3 long given up
  double there = 1;         // how much of what is sold at it is still there
  uint32_t look = 0;
};
void CheckoutLane(Piece& p, const Checkout& s);

} // namespace parts
} // namespace mesh
} // namespace yr
