// What the meshers of the later levels (Core/YRPlan.h) hand to the game: one 20 m chunk of the map at a time.
// Same frames, buffers and surfaces as the other levels (YRRegionMesh.h); walls stand at any angle here,
// so collision comes as upright boxes turned about the vertical.
#pragma once

#include "Core/YRPlan.h"
#include "Mesh/YRRegionMesh.h"

namespace yr {
namespace mesh {

/** An upright box, `turn` radians from +x towards +z. */
struct TurnedBox { double x = 0, z = 0, turn = 0, hx = 0, hz = 0, y0 = 0, y1 = 0; };

struct ChunkBuild {
  int chunk = -1;
  Piece main; // its own collision list stays empty
  std::vector<TurnedBox> solid;
  /** Lamps of this chunk by their colour: into main.surf[lens[0]] and [lens[1]]; `fixture` counts in the map's lamps. */
  std::vector<LensRef> cold, warm;
  Surface lens[2] = {Surface::TubeLens, Surface::WarmTube};
};

/** The leaf of a way out, counted from its hinge at (x, z); it opens by `swing` (as ExitLeaf). `shut`: what it fills until then, for collision. */
struct DoorLeaf { Piece piece; double x = 0, z = 0, swing = 0; TurnedBox shut; };

} // namespace mesh
} // namespace yr
