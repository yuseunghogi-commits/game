// Owns the current level's logical world and keeps the rendered world in step with it.
//
//   logical (YRSpatial)         geometry (YRMeshing)          presentation (this module)
//   yr::World, yr::Director --> yr::mesh::BuildRegion ------> AYRRegionActor (meshes, boxes, proxies)
//   residency, topology,        BuildEdge, BuildShell         streaming, seams, lights, audio
//   phenomena, lighting rules                                 save/load, fall guard
//
// Each frame, before the player moves (a TG_PrePhysics tick function that the pawn and its movement
// component depend on): carry the player across passage seams, observe, let the director generate
// a slice and commit what nobody can see, stream region actors, keep boundary stand-ins complete,
// turn events into cues, and assign the light pool.
#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "Core/YRDirector.h"
#include "Core/YRExit.h"
#include "Core/YRLightField.h"
#include "YRWorldSubsystem.generated.h"

class AYRRegionActor;
class AYRLightRig;
class UYRMaterialLibrary;
class UYRCollisionSet;
class UAudioComponent;
class APostProcessVolume;
class USoundAttenuation;
class UYRWorldSubsystem;

USTRUCT()
struct FYRWorldTickFunction : public FTickFunction
{
	GENERATED_BODY()
	UYRWorldSubsystem* Owner = nullptr;
	virtual void ExecuteTick(float DeltaTime, ELevelTick TickType, ENamedThreads::Type CurrentThread, const FGraphEventRef& MyCompletionGraphEvent) override;
	virtual FString DiagnosticMessage() override { return TEXT("YRWorldSubsystem"); }
};
template <>
struct TStructOpsTypeTraits<FYRWorldTickFunction> : public TStructOpsTypeTraitsBase2<FYRWorldTickFunction>
{
	enum { WithCopy = false };
};

UCLASS()
class YELLOWROOMS_API UYRWorldSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Deinitialize() override;

	/** Build the logical world, materials, shell, light pool and tick (idempotent). The game mode calls it. */
	void Begin();
	bool HasBegun() const { return Director.IsValid(); }
	/** Build the regions around a point now (spawn, load): collision exists before the player does. */
	void PrepareArea(const FVector& Where);
	FVector StartLocation() const;
	FRotator StartRotation() const;
	bool IsJumpAllowed() const { return Level.allowJump; }

	bool SaveToSlot(const FString& Slot);
	bool LoadFromSlot(const FString& Slot);
	FString DebugText() const;

	/** The part of Level 1's lock the player is looking at from close by; None while it moves. */
	yr::ExitPart AimedPart() const;
	/** Turn the dial (on, or back) or pull the lever the player is looking at. */
	void UseExit(bool bBack);

	/** Region actors currently built (streamed in), by region index. */
	const TMap<int32, TObjectPtr<AYRRegionActor>>& BuiltRegions() const { return Regions; }
	const yr::World& LogicalWorld() const { return World; }

	void GameTick(float DeltaSeconds);

	// measurements (game thread, ms) and counters, shown by the debug overlay
	float LastDirectorMs = 0, LastStreamingMs = 0, LastLightingMs = 0, WorldBuildMs = 0, LastBuildMs = 0;
	int32 FallRecoveries = 0, Builds = 0, SeamCrossings = 0;

private:
	void HandleSeams(APawn* Pawn);
	void GuardFall(APawn* Pawn);
	void Stream();
	void UpdateEdges();
	void HandleEvents();
	void UpdateLights(const yr::Camera2D& Cam, float DeltaSeconds);
	/** Move the way out along, and carry the player off once through it. */
	void TickExit(APawn* Pawn, float DeltaSeconds);
	/** Put the door as it is this moment onto its region's actor. */
	void PoseExit();
	/** Replace the world and put the player into it. */
	void EnterWorld(yr::World&& Next, int32 NextSeed, const FVector& Where, const FRotator& Look);
	void Rebuild(int32 Region);
	void Release(int32 Region);
	void MakeDirector(uint32 DirectorSeed);
	/** Everything that depends on which level World is: materials, sounds, shell, lights. Replaces the previous level's. */
	void DressLevel();
	void BuildShell();
	void SetupPostProcess();
	void UpdateSound(int32 NearLit);
	bool IsHall() const { return Level.layout == yr::Layout::Bays; }
	void HookPawn(APawn* Pawn);
	void UnhookPawn();
	TArray<float> FixtureBrightness(int32 Region) const;
	APawn* Player() const;

	yr::World World;
	yr::LevelProfile Level;
	TUniquePtr<yr::Director> Director;
	yr::StartInfo Start{};
	int32 Seed = 0;

	FYRWorldTickFunction TickFn;
	UPROPERTY() TObjectPtr<UYRMaterialLibrary> Library;
	UPROPERTY() TMap<int32, TObjectPtr<AYRRegionActor>> Regions;
	/** Released region actors, hidden and kept for reuse (no spawn/destroy churn while streaming). */
	UPROPERTY() TArray<TObjectPtr<AYRRegionActor>> Pool;
	UPROPERTY() TObjectPtr<AActor> Shell;
	UPROPERTY() TObjectPtr<AYRLightRig> Rig;
	UPROPERTY() TObjectPtr<UAudioComponent> Hum;
	UPROPERTY() TObjectPtr<UAudioComponent> RoomTone;
	UPROPERTY() TObjectPtr<USoundAttenuation> DripRange;
	UPROPERTY() TObjectPtr<APostProcessVolume> PostProcess;
	double NextDrip = 0;

	/** What Level 1's way out is doing, and for how long (s). */
	enum class EExitShow : uint8 { Still, Spinning, Opening, Leaving };
	EExitShow ExitShow = EExitShow::Still;
	double ExitTime = 0;
	yr::ColumnNo Tried, Shown; // the number last tried; what the dials on screen show

	std::vector<yr::Residency> Residency;
	FVector LastPlayerPos = FVector::ZeroVector;
	bool bHavePos = false;
	FVector LastSafePos = FVector::ZeroVector;
	bool bHaveSafePos = false;
	TWeakObjectPtr<APawn> HookedPawn;

	/** Temporary light sag per region (warning cue): multiplier and until when. */
	TMap<int32, TPair<float, double>> Sag;
	TSet<int32> DirtyFixtures;
	double LightTimer = 0;
	/** What each troffer lights (kept until walls near it change) and what the player can see of it. */
	yr::LightField LightField;
	TArray<uint64> PendingReach;
	/** Which troffer each pool light shows, so lights stay put while still chosen. */
	TArray<uint64> SlotFixture;
};
