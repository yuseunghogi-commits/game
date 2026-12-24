// What stands and hangs in rooms for machines: made for the pipe corridors (YRPipeMesh.cpp), used by later levels too.
// Private to the meshing module.
#pragma once

#include "YRDressing.h"

namespace yr {
namespace mesh {
namespace parts {

/** One of pipes::Thing, with its collision. */
void PlantThing(ChunkBuild& out, const plan::Prop& o);
/** A straight length of pipe, `look` one of pipes::Look, with its joints. */
void PlantPipe(Piece& p, V3 a, V3 b, double r, int look);
/** A box for cables on a wall; its conduit goes up to `up` above it. */
void JunctionBoxOn(Piece& p, const Base& b, double w, double h, double up, Rng& r);
void ToolBoardOn(Piece& p, const Base& b, double w, double h, Rng& r);
/** A grating in the floor. */
void DrainAt(Piece& p, plan::P2 q, double turn, double w, double d);
/** A bare tube in its holder with a guard of wire, hung from `top`. */
void PlantTube(Piece& p, const plan::Lamp& l, double top, bool burns);

} // namespace parts
} // namespace mesh
} // namespace yr
