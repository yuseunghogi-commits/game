// Owns the logical world and the reconstruction director, and keeps the rendered world in step
// with it: region actors are built for resident regions (streaming), rebuilt when a region is
// committed, released when dormant; passage seams carry the player across non-Euclidean links;
// the nearest lit troffers get real rect lights; director events become light and sound cues.
//
// Stability rules (Phase 2a):
//  - collision near the player is cooked synchronously (start, seams, loads, nearby rebuilds);
//    a fall guard puts the player back if they ever drop below the floor anyway;
//  - a built region stands in for a neighbour's boundary walls while that neighbour is not built;
//  - a rect light never reaches floor it cannot see: it either casts shadows or its radius is cut
//    to the leak-free radius the spatial core computes on the occupancy grid.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/YRDirector.h"
#include "YRWorldManager.generated.h"

class AYRRegionActor;
class UYRMaterials;
class URectLightComponent;
class UAudioComponent;
class UYRHumWave;

UCLASS()
class YELLOWROOMS_API AYRWorldManager : public AActor
{
	GENERATED_BODY()
public:
	AYRWorldManager();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	/** World seed (Level 0 default). */
	UPROPERTY(EditAnywhere, Category = "Yellow Rooms") int32 Seed = 20190513;
	/** Rect lights given to the nearest lit troffers (the rest are emissive + Lumen only). */
	UPROPERTY(EditAnywhere, Category = "Yellow Rooms") int32 LightBudget = 40;
	/**
	 * Of those, how many cast shadows. Only a shadowed light may reach past a wall; an unshadowed one
	 * is limited to the troffer's leak-free radius (most troffers near walls need a shadowed light).
	 */
	UPROPERTY(EditAnywhere, Category = "Yellow Rooms") int32 ShadowedLights = 24;
	/** Attenuation radius of a pool light (cm). */
	UPROPERTY(EditAnywhere, Category = "Yellow Rooms") float LightRadiusCm = 700.f;
	/** An unshadowed light cut shorter than this would not reach the floor: it is not used (cm). */
	UPROPERTY(EditAnywhere, Category = "Yellow Rooms") float MinUnshadowedRadiusCm = 300.f;
	/** Leak-free radius computations per frame (about 0.07 ms each on the core tests' CPU). */
	UPROPERTY(EditAnywhere, Category = "Yellow Rooms") int32 LeakChecksPerFrame = 6;
	/** Regions closer than this to the player get synchronous collision when (re)built (m). */
	UPROPERTY(EditAnywhere, Category = "Yellow Rooms") float SyncCollisionDistanceM = 8.f;
	/** How long an asynchronously cooked region is not trusted for collision (s). */
	UPROPERTY(EditAnywhere, Category = "Yellow Rooms") float CollisionGraceSeconds = 1.f;
	/** Generation time budget per frame (ms); the director's job runs in slices within it. */
	UPROPERTY(EditAnywhere, Category = "Yellow Rooms") float GenerationBudgetMs = 2.0f;
	/** Region actors built per frame at most (streaming). */
	UPROPERTY(EditAnywhere, Category = "Yellow Rooms") int32 BuildsPerFrame = 1;
	UPROPERTY(EditAnywhere, Category = "Yellow Rooms") bool bShowDebug = false;

	/** Build the logical world (idempotent; the game mode calls it before spawning the player). */
	void InitWorld();
	/** Build the regions around a point now, with synchronous collision (spawn, load). */
	void PrepareArea(const FVector& Where);
	FVector StartLocation() const;
	FRotator StartRotation() const;
	bool IsJumpAllowed() const { return Level.allowJump; }

	/** Interaction: toggle the light group of a switch component. */
	bool ToggleSwitch(UPrimitiveComponent* Switch);
	bool SaveToSlot(const FString& Slot);
	bool LoadFromSlot(const FString& Slot);
	FString DebugText() const;

	// measurements (game thread, ms)
	float LastDirectorMs = 0, LastStreamingMs = 0, LastLightingMs = 0, WorldBuildMs = 0;
	int32 FallRecoveries = 0;
	int32 SyncBuilds = 0, AsyncBuilds = 0;

private:
	void Stream();
	void UpdateLights(const FVector& Eye);
	void HandleEvents();
	void HandleSeams();
	void Rebuild(int32 Region, bool bForceSync = false);
	bool NeedsSyncCollision(int32 Region) const;
	void UpdateEdges();
	void GuardFall(APawn* Pawn);
	void MakeDirector(uint32 DirectorSeed);
	TArray<float> FixtureBrightness(int32 Region) const;
	APawn* Player() const;

	yr::World World;
	yr::LevelProfile Level;
	TUniquePtr<yr::Director> Director;
	yr::StartInfo Start{};
	FVector LastPlayerPos = FVector::ZeroVector;
	bool bHavePos = false;

	UPROPERTY() TObjectPtr<UYRMaterials> Materials;
	UPROPERTY() TMap<int32, TObjectPtr<AYRRegionActor>> Regions;
	UPROPERTY() TArray<TObjectPtr<URectLightComponent>> LightPool;
	UPROPERTY() TObjectPtr<UAudioComponent> HumComponent;
	UPROPERTY() TObjectPtr<UYRHumWave> Hum;

	std::vector<yr::Residency> Residency;
	/** Temporary light sag per region (warning cue): multiplier and until when. */
	TMap<int32, TPair<float, double>> Sag;
	TSet<int32> DirtyFixtures;
	double LightTimer = 0;
	/** Leak-free radius per troffer (key: region << 32 | fixture); cleared when walls change. */
	TMap<uint64, float> LeakCache;
	/** Troffers whose leak-free radius the pool asked for; computed LeakChecksPerFrame at a time. */
	TArray<uint64> PendingLeak;
	/** Which troffer each pool light shows (same key), so lights stay put while still chosen. */
	TArray<uint64> SlotFixture;
	FVector LastSafePos = FVector::ZeroVector;
	bool bHaveSafePos = false;
	TWeakObjectPtr<APawn> PrereqPawn;
};
