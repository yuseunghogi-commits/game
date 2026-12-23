// Meshes and collision of Level 2, the pipe corridors (Core/YRPipes.h), one chunk of its map at a time.
// Same frames, buffers and surfaces as the other levels (YRRegionMesh.h); walls stand at any angle here,
// so collision comes as upright boxes turned about the vertical.
#pragma once

#include "Core/YRPipes.h"
#include "Mesh/YRRegionMesh.h"

namespace yr {
namespace mesh {

/** An upright box, `turn` radians from +x towards +z. */
struct TurnedBox { double x = 0, z = 0, turn = 0, hx = 0, hz = 0, y0 = 0, y1 = 0; };

struct ChunkBuild {
  int chunk = -1;
  Piece main; // its own collision list stays empty
  std::vector<TurnedBox> solid;
  /** Lamps of this chunk by the colour of their tube: into main.surf[TubeLens] and [WarmTube]; `fixture` counts in the map's lamps. */
  std::vector<LensRef> cold, warm;
};
/** `fuses`: a lamp that has been taken out leaves its empty holder. */
ChunkBuild BuildPipeChunk(const pipes::Level& level, int chunk, const pipes::Fuses& fuses);

/** The iron door's leaf, counted from its hinge at (x, z); it opens by `swing` (as ExitLeaf) into the dark. */
struct IronLeaf { Piece piece; double x = 0, z = 0, swing = 0; TurnedBox shut; };
IronLeaf BuildIronLeaf(const pipes::Level& level);
/** The lock over it, in the level's own coordinates; its lamp burns red while there is current. */
Piece BuildIronLock(const pipes::Level& level, bool live);

} // namespace mesh
} // namespace yr
