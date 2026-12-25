// What stands in stations, and their stairs: made for the interchange station (YRStationMesh.cpp), used by later levels too.
// Private to the meshing module.
#pragma once

#include "Core/YRGlow.h"
#include "Core/YRMetro.h"
#include "YRPlanMeshParts.h"

namespace yr {
namespace mesh {
namespace parts {

/** Metal that somebody looks after: nothing comes off it, from this corner of it on. */
inline void Kept(Piece& p, size_t from = 0) { std::vector<float>& c = p.surf[static_cast<size_t>(Surface::Metal)].col; for (size_t k = from * 4 + 3; k < c.size(); k += 4) c[k] = 0; }
/** One of metro::Thing, with its collision. `line`: the colour of what is painted; `shell`: of its seats, if not their own. */
void StationThing(ChunkBuild& out, const plan::Prop& o, Tint line, const Tint* shell = nullptr);
/** Is it a machine that still has its light, and what falls out of its pane; `up`: its floor. */
bool Sells(const plan::Prop& o);
void VendingLight(const plan::Prop& o, double up, glow::Field& out);
/** A tube in a case under a ceiling at `top`; or a wide one. */
void TubeFitting(Piece& p, const plan::Lamp& l, double top, bool wide);
/** One flight of stairs, from the lower storey's floor. */
struct StairsLook { Surface wall = Surface::Tile; Tint glaze{.76f, .76f, .69f}, band{.13f, .34f, .33f}, lid{.68f, .67f, .60f}, step{.54f, .53f, .48f}; };
Piece StairsPiece(const metro::Stairs& s, const StairsLook& look, uint32_t salt);
/** Its walls, its ceiling and its lamps. */
void StairsLight(const metro::Stairs& s, glow::Field& out, double candela, glow::V3 white);

} // namespace parts
} // namespace mesh
} // namespace yr
