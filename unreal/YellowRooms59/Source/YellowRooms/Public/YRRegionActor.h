// The rendered and physical presence of one logical region.
//
// Everything is built by yr::mesh (engine-independent, tested) from the logical world; this actor
// only uploads it:
//   - Surfaces: one procedural mesh, one section per surface kind (no collision of its own);
//   - Moving:   the wall of a gradual phenomenon, offset as the core advances it;
//   - Edge[2]:  stand-ins for the east/south boundary walls that the neighbours own, shown only
//               while that neighbour is not built (no gaps in long views, no double walls);
//   - Door:     the leaf of Level 1's way out in the region that has it; it turns on its hinge;
//   - collision: box sets (UYRCollisionSet) from the core's solids: immediate, no cooking;
//   - Lumen proxies: hidden instanced cubes standing in for walls, floor, ceiling and lenses in the
//               global illumination (procedural meshes have no distance fields / surface cards).
//
// Lifecycle: every component is a default subobject created once with a fixed name; a rebuild
// replaces section data and boxes in place. Nothing is created or destroyed at runtime, so there
// are no name collisions, no pending-kill components and no leaks however often a region is
// rebuilt (the Phase 2a lifecycle fix, by construction).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Mesh/YRRegionMesh.h"
#include "YRRegionActor.generated.h"

class UProceduralMeshComponent;
class UInstancedStaticMeshComponent;
class UYRCollisionSet;
class UYRMaterialLibrary;

UCLASS(NotPlaceable)
class YELLOWROOMS_API AYRRegionActor : public AActor
{
	GENERATED_BODY()
public:
	AYRRegionActor();

	/** (Re)build from the logical world's current state of `Region`. */
	void Build(const yr::World& World, int32 Region, UYRMaterialLibrary* Library);
	/** Offset the moving wall to the core's current progress. */
	void UpdateMotion(const yr::RegionState& Reg);
	/** Lens brightness per fixture (AllFixtures order), 0..1; updates vertex colours and proxies. */
	void SetFixtureBrightness(const TArray<float>& Brightness);

	/** Lens brightness of a fixture as it was last shown; 0 before that. */
	float ShownBrightness(int32 K) const { return LastBrightness.IsValidIndex(K) ? LastBrightness[K] : 0.f; }

	/** Level 1's way out, in the region that has it: how far it stands open (0 to 1), and what its keypad shows. */
	void SwingDoor(double Open);
	void ShowPad(const yr::World& World, const yr::mesh::PadLook& Look);

	/** Return to the pool: drop the Lumen proxies and collision so a hidden actor costs nothing. */
	void Park();

	/** Rebuild the stand-in of side 0 (east) or 1 (south) if its owner's walls changed. */
	void BuildEdge(const yr::World& World, int32 Side);
	void SetEdgeActive(int32 Side, bool bActive);
	bool IsEdgeActive(int32 Side) const { return Side >= 0 && Side < 2 && bEdgeActive[Side]; }
	bool EdgeStale(const yr::World& World, int32 Side) const;

	int32 GetRegion() const { return Region; }
	uint32 GetBuiltVersion() const { return BuiltVersion; }
	int32 GetBuildCount() const { return BuildCount; }
	int32 NumCollisionBoxes() const;
	/** Components this actor owns (fixed: the same after every rebuild). */
	int32 NumOwnedComponents() const;

	/** Hidden instanced cubes that let Lumen see the region (follows UYRSettings::bUseLumen). */
	static bool bUseLumenProxies;

private:
	void ShowDoor(const yr::World& World);
	void Upload(UProceduralMeshComponent* Mesh, const yr::mesh::Piece& Piece, UYRMaterialLibrary* Library, bool bKeepLens);
	void BuildProxies(const yr::World& World, const yr::mesh::RegionBuild& B, UYRMaterialLibrary* Library);

	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Surfaces;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Moving;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> EdgeEast;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> EdgeSouth;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Door;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Pad;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UYRCollisionSet> Collision;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UYRCollisionSet> MovingCollision;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UYRCollisionSet> EdgeEastCollision;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UYRCollisionSet> EdgeSouthCollision;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UYRCollisionSet> DoorCollision;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> ProxyWalls;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> ProxyFloor;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> ProxyCeiling;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> ProxyLenses;
	UPROPERTY() TObjectPtr<UYRMaterialLibrary> Lib;

	UProceduralMeshComponent* EdgeMesh(int32 Side) const { return Side == 0 ? EdgeEast.Get() : EdgeSouth.Get(); }
	UYRCollisionSet* EdgeCollision(int32 Side) const { return Side == 0 ? EdgeEastCollision.Get() : EdgeSouthCollision.Get(); }

	int32 Region = -1;
	uint32 BuiltVersion = 0;
	int32 BuildCount = 0;
	int32 EdgeOwnerIndex[2] = {-1, -1};
	uint32 EdgeVersion[2] = {0, 0};
	bool bEdgeActive[2] = {false, false};
	double DoorTurn = 0; // degrees when it stands open

	/** The lens section as uploaded (engine frame), kept to update its colours alone. */
	yr::mesh::Surface LensSurface = yr::mesh::Surface::TrofferLens;
	yr::mesh::Buffer Lens;
	std::vector<yr::mesh::LensRef> LensRefs;
	TArray<FVector> LensVerts, LensNormals;
	TArray<FVector2D> LensUV0, LensUV1;
	TArray<float> LastBrightness;
};
