// Meshes and collision of Level 13, Bryony Court (Core/YRCourt.h), one chunk of its map at a time.
#pragma once

#include "Core/YRCourt.h"
#include "Mesh/YRPlanMesh.h"

namespace yr {
namespace mesh {

/** Everything of a chunk but what its windows with scenes show; nobody gets through any window. */
ChunkBuild BuildCourtChunk(const court::Level& level, int chunk);
/** What the window of one stage shows, in the level's own coordinates: a scene, or its curtains drawn. */
Piece BuildCourtScene(const court::Level& level, int stage, const court::Show& show);
/** Those of a whole yard in one piece. */
Piece BuildCourtScenes(const court::Level& level, const court::State& state, int yard);

/** Scenes are built this deep (m) and pressed into kNicheDeep, so that from about kSceneEye before the window they look it. */
constexpr double kSceneDeep = 7.0, kSceneEye = 2.0, kSceneEyeHigh = 1.45;
/** Where a point of a scene ends up: across, up, and in from the back of the wall. */
void PressScene(double& x, double& y, double& deep);

} // namespace mesh
} // namespace yr
