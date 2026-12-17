// Owns the logical world and the reconstruction director, and keeps the rendered world in step
// with it: region actors are built for resident regions (streaming), rebuilt when a region is
// committed, released when dormant; passage seams carry the player across non-Euclidean links;
// the nearest lit troffers get real rect lights; director events become light and sound cues.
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
	UPROPERTY(EditAnywhere, Category = "Yellow Rooms") int32 ShadowedLights = 10;
	/** Generation time budget per frame (ms); the director's job runs in slices within it. */
	UPROPERTY(EditAnywhere, Category = "Yellow Rooms") float GenerationBudgetMs = 2.0f;
	/** Region actors built per frame at most (streaming). */
	UPROPERTY(EditAnywhere, Category = "Yellow Rooms") int32 BuildsPerFrame = 1;
	UPROPERTY(EditAnywhere, Category = "Yellow Rooms") bool bShowDebug = false;

	/** Build the logical world (idempotent; the game mode calls it before spawning the player). */
	void InitWorld();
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

private:
	void Stream();
	void UpdateLights(const FVector& Eye);
	void HandleEvents();
	void HandleSeams();
	void Rebuild(int32 Region);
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
};
