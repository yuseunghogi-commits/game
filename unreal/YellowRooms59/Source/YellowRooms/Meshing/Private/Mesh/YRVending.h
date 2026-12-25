// Machines that sell cold drinks and something to go with them, and the booth where one pays to go in: things that stand
// open to the eye behind a pane, so that all of what is in them has a body. Private to the meshing module.
#pragma once

#include "YRPlanMeshParts.h"

namespace yr {
namespace mesh {
namespace parts {

/** A machine: `f` at the foot of its front, x to the right for whoever stands before it, z towards them. */
struct Vendor {
  Base f;
  double w = .95, d = .75, h = 1.85;
  Tint body{.62f, .14f, .12f};
  int age = 0;       // 0 looked after to 3 long given up
  double lit = 0;    // how much it shines from within, 0 to 1
  uint32_t look = 0;
};
void VendingMachine(Piece& p, const Vendor& v);

/** A booth of wood and glass to sit in, `b` in its middle on the floor; one pays on its z side, its door is at the back. */
struct Kiosk {
  Base b;
  double w = 1.7, d = 1.1, h = 2.4;
  Tint wood{.40f, .22f, .14f}, metal{.52f, .40f, .20f};
  int age = 0;
  double lit = 0;
  uint32_t look = 0;
};
void TicketBooth(Piece& p, const Kiosk& v);

} // namespace parts
} // namespace mesh
} // namespace yr
