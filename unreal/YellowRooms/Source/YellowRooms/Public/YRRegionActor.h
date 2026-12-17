// The rendered and collidable form of one region, built from its logical content. It is rebuilt
// from scratch whenever the region's content version changes (the director only commits when the
// region cannot be seen, so a rebuild never pops in view). A wall in gradual motion lives in its own
// component and is offset every frame.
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

	void Build(const yr::World& World, int32 RegionIndex, UYRMaterials* Materials);
	/** Offset of the moving wall (gradual phenomenon), progress 0..1. */
	void UpdateMotion(const yr::RegionState& Region);
	/** Re-apply troffer emissive states (switches, warnings, flicker) without rebuilding geometry. */
	void RefreshFixtures(const yr::World& World, const TArray<float>& Brightness);

	int32 Region = -1;
	uint32 BuiltVersion = 0;
	TArray<FYRFixtureRef> Fixtures;
	/** Light switch panels: component -> fixture group. */
	UPROPERTY() TMap<TObjectPtr<UPrimitiveComponent>, int32> Switches;

private:
	UProceduralMeshComponent* NewMesh(const TCHAR* Name, bool bCollision);
	UPROPERTY() TObjectPtr<USceneComponent> Root;
	UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> Meshes;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> MovingWall;
	UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> TrofferSets;
	UPROPERTY() TObjectPtr<UYRMaterials> Mats;
	int32 MovingWallIndex = -1;
};
