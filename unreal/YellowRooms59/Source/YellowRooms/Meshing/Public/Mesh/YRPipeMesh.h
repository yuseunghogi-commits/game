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
/** The frame it hangs in, in the level's own coordinates. */
Piece BuildIronFrame(const pipes::Level& level);
/** What is there while the lamp before it burns: nothing but wall, with what one runs into. */
ChunkBuild BuildIronBlank(const pipes::Level& level);

} // namespace mesh
} // namespace yr
