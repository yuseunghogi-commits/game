// The rendered and collidable form of one region, built from its logical content. It is rebuilt
// from scratch whenever the region's content version changes (the director only commits when the
// region cannot be seen, so a rebuild never pops in view). A wall in gradual motion lives in its own
// component and is offset every frame.
//
// Component lifecycle: every build destroys the previous build's components and creates new ones
// under names made unique within the actor (Walls_0, Walls_1, ...), registered as instance
// components, so a rebuild in the same frame never collides with a component still pending kill.
//
// Collision: built synchronously when the player is (or may soon be) near the region, otherwise
// cooked asynchronously; CollisionSettled() says when the async cook can be relied on.
//
// Region edges: a region owns the wall lines on its west and north boundaries only. Its east and
// south boundaries are drawn by the neighbours; while a neighbour is not built, this actor stands
// in for that neighbour's boundary walls (an "edge" component per side, switched by the manager).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/YRWorld.h"
#include "YRRegionActor.generated.h"

class UProceduralMeshComponent;
class UInstancedStaticMeshComponent;
class UYRMaterials;
class UPrimitiveComponent;

USTRUCT()
struct FYRFixtureRef
{
	GENERATED_BODY()
	int32 Index = -1; // into AllFixtures(content)
	FVector Location = FVector::ZeroVector;
	bool bAlongX = true;
};

UCLASS()
class YELLOWROOMS_API AYRRegionActor : public AActor
{
	GENERATED_BODY()
public:
	AYRRegionActor();

	void Build(const yr::World& World, int32 RegionIndex, UYRMaterials* Materials, bool bSyncCollision);
	/** Rebuild the stand-in for the neighbour-owned boundary walls of one side (0 east, 1 south). */
	void BuildEdge(const yr::World& World, int32 Side, bool bSyncCollision);
	/** Show and collide the stand-in (neighbour not built) or hide it and drop its collision. */
	void SetEdgeActive(int32 Side, bool bActive, bool bKeepCollision = false);
	/** The neighbour's walls changed since the stand-in was made. */
	bool EdgeStale(const yr::World& World, int32 Side) const;
	bool IsEdgeActive(int32 Side) const { return Side >= 0 && Side < 2 && bEdgeActive[Side]; }
	/** Collision built synchronously, or the async cook has had its grace period. */
	bool CollisionSettled(double Now, double GraceSeconds) const { return bSyncCollision || Now - BuildTime >= GraceSeconds; }
	/** Offset of the moving wall (gradual phenomenon), progress 0..1. */
	void UpdateMotion(const yr::RegionState& Region);
	/** Re-apply troffer emissive states (switches, warnings, flicker) without rebuilding geometry. */
	void RefreshFixtures(const yr::World& World, const TArray<float>& Brightness);

	int32 Region = -1;
	uint32 BuiltVersion = 0;
	bool bSyncCollision = false;
	double BuildTime = 0;
	/** Builds so far (names of this actor's components carry it). */
	int32 BuildCount = 0;
	TArray<FYRFixtureRef> Fixtures;
	/** Light switch panels: component -> fixture group. */
	UPROPERTY() TMap<TObjectPtr<UPrimitiveComponent>, int32> Switches;

	/** Components created by the current build (tests / debug). */
	int32 LiveComponentCount() const;

private:
	UProceduralMeshComponent* NewMesh(const TCHAR* Name, bool bCollision, bool bSync);
	void DestroyBuiltComponents();
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Edge[2];
	int32 EdgeOwnerIndex[2] = {-1, -1};
	uint32 EdgeVersion[2] = {0, 0};
	bool bEdgeActive[2] = {false, false};
	UPROPERTY() TObjectPtr<USceneComponent> Root;
	UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> Meshes;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> MovingWall;
	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> TrofferSets;
	UPROPERTY() TObjectPtr<UYRMaterials> Mats;
	int32 MovingWallIndex = -1;
};
