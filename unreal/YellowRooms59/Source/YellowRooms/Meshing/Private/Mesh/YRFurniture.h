// More of what people live with, for the levels that have rooms to live in (Level 3 and later): each fills
// the box of its Prop, its back (+z) to the wall behind it.
// Private to the meshing module.
#pragma once

#include "YRDressing.h"
#include "YRCloth.h"
#include "YRHousehold.h"
#include "YRShelved.h"

namespace yr {
namespace mesh {
namespace parts {

/** A chest of drawers; with `glass` a mirror stands on it. */
void Dresser(Household& k, bool glass);
/** Which of them have one, and how far it reaches above the chest (m). */
inline bool HasGlass(const plan::Prop& o) { return o.look % 3 != 0; }
inline double GlassHigh(const plan::Prop& o) { return HasGlass(o) ? .84 : 0; }
/** A lamp on a stem that is out. */
void Floorlamp(Household& k);
/** A small round table with something on it. */
void SideTable(Household& k);
/** A travelling trunk. */
void Trunk(Household& k);
/** Three leaves of a screen. */
void Screen(Household& k);
/** A long low cupboard with crockery on it. */
void Sideboard(Household& k);
void Bookcase(Household& k, double fill);
/** Wicker, with washing in it. */
void Basket(Household& k);
void Ironing(Household& k);
/** A narrow table against the wall of a corridor. */
void Console(Household& k);
/** A telephone without a dial. */
void Telephone(Piece& p, const Base& b);
/** A pillow, a blanket, a towel: soft and folded, `w` x `d`, lying on y = 0. */
void Folded(Piece& p, const Base& b, double w, double d, double h, Tint t);
/** A stack of chairs' worth of boxes: cartons one on the other. */
void Cartons(Household& k);

} // namespace parts
} // namespace mesh
} // namespace yr
