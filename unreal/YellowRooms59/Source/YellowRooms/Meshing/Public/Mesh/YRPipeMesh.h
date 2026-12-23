// Meshes and collision of Level 2, the pipe corridors (Core/YRPipes.h), one chunk of its map at a time.
// Same frames, buffers and surfaces as the other levels (YRRegionMesh.h); walls stand at any angle here,
// so collision comes as upright boxes turned about the vertical.
#pragma once

#include "Core/YRPipes.h"
#include "Mesh/YRPlanMesh.h"

namespace yr {
namespace mesh {

/** `fuses`: a lamp that has been taken out leaves its empty holder. */
ChunkBuild BuildPipeChunk(const pipes::Level& level, int chunk, const pipes::Fuses& fuses);

/** The iron door's leaf; it opens into the dark. */
using IronLeaf = DoorLeaf;
IronLeaf BuildIronLeaf(const pipes::Level& level);
/** The lock over it, in the level's own coordinates; its lamp burns red while there is current. */
Piece BuildIronLock(const pipes::Level& level, bool live);

} // namespace mesh
} // namespace yr
