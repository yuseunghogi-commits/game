// Owns the current level's logical world and keeps the rendered world in step with it.
//
//   logical (YRSpatial)         geometry (YRMeshing)          presentation (this module)
//   yr::World, yr::Director --> yr::mesh::BuildRegion ------> AYRRegionActor (meshes, boxes)
//   residency, topology,        BuildEdge, BuildShell         streaming, seams, lights, audio
//   phenomena, lighting rules                                 save/load, fall guard
//
// Each frame, before the player moves (a TG_PrePhysics tick function that the pawn and its movement
// component depend on): carry the player across passage seams, observe, let the director generate
// a slice and commit what nobody can see, stream region actors, keep boundary stand-ins complete,
// turn events into cues, and assign the light pool.
//
// From Level 2 on a level is one large map laid out once (YRPlanLevel.h). While the player is in
// one there is no region world and no director; what is common to all levels stays here: the player's
// passage from one to the next, folded passages, the fall guard, saving, light pool and post process.
#pragma once

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "Engine/EngineBaseTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "Core/YRDirector.h"
#include "Core/YRExit.h"
#include "Core/YRLightField.h"
#include "Mesh/YRRegionMesh.h"
#include "YRPlanLevel.h"
#include "YRWorldSubsystem.generated.h"

class AYRRegionActor;
class AYRLightRig;
class AYRSeamCorridor;
class UYRMaterialLibrary;
class UYRCollisionSet;
class UYRAcoustics;
class UYRCreatures;
class UYRSaveGame;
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
	bool HasBegun() const { return bBegun; }
	/** Build the regions around a point now (spawn, load): collision exists before the player does. */
	void PrepareArea(const FVector& Where);
	FVector StartLocation() const;
	FRotator StartRotation() const;
	bool IsJumpAllowed() const { return Level.allowJump || SeamWay > kHopFromM; }
	/** The level itself moves the player and turns the view, any way up (Level 0.5). */
	bool IsAfloat() const { return Place && Place->MovesPlayer(); }
	/** How far the player is into the corridor that leads out of Level 0 (m); 0 anywhere else. */
	double WayIntoSeam() const { return SeamWay; }

	bool SaveToSlot(const FString& Slot);
	bool LoadFromSlot(const FString& Slot);
	FString DebugText() const;

	/** The key of Level 1's keypad the player is looking at from close by; exitpad::kNone away from it and while it takes none. */
	int32 AimedKey() const;
	/** What a click would do with what the player is looking at from close by, for the bottom of the screen; empty for nothing. */
	FString AimHint() const;
	/** Do it: press that key (or clear what has been typed), or whatever this level has to be handled. */
	void Use(bool bClear);

	/** Region actors currently built (streamed in), by region index. */
	const TMap<int32, TObjectPtr<AYRRegionActor>>& BuiltRegions() const { return Regions; }
	const yr::World& LogicalWorld() const { return World; }
	/** The level laid out once that the player is in; null in Levels 0 and 1. */
	UYRPlanLevel* PlanLevel() const { return Place; }

	void GameTick(float DeltaSeconds);

	// measurements (game thread, ms) and counters, shown by the debug overlay
	float LastDirectorMs = 0, LastStreamingMs = 0, LastLightingMs = 0, WorldBuildMs = 0, LastBuildMs = 0;
	int32 FallRecoveries = 0, Builds = 0, SeamCrossings = 0, TimesCaught = 0;
	float LastCreaturesMs = 0;

private:
	/** Carry the player across a seam or a fold: identical surroundings on both sides, so position, heading and velocity go along. */
	void HandleSeams(APawn* Pawn);
	void Carry(APawn* Pawn, const FVector& To, double OldYaw, double NewYaw);
	void TickRegions(APawn* Pawn, const yr::Camera2D& Cam, float DeltaSeconds);
	void PressKeypad(bool bClear);
	/** Level 0's way out: weight goes, bit by bit, and what comes next is made ready. */
	void TickSeam(APawn* Pawn);
	/** The engine moves the pawn (or the level does): its movement and its capsule on or off. */
	void SetWalking(APawn* Pawn, bool bWalking);
	/** Lay out one of the first two levels anew and put the player at its start. */
	void EnterRegions(const yr::LevelProfile& Which);
	void GuardFall(APawn* Pawn);
	/** What lives here: move it on, and see to a player it has got hold of. */
	void TickCreatures(APawn* Pawn, const yr::Camera2D& Cam, float DeltaSeconds);
	/** Everything goes dark, and after a while the player wakes up where they have been before. What they have done in the level stays done. */
	void BlackOut(APawn* Pawn);
	void WakeUp(APawn* Pawn, const yr::Camera2D& Cam);
	void Stream();
	void UpdateEdges();
	void HandleEvents();
	void UpdateLights(const yr::Camera2D& Cam, float DeltaSeconds);
	/** Move the way out along, and carry the player off once through it. */
	void TickExit(APawn* Pawn, float DeltaSeconds);
	/** Put the door and its keypad as they are this moment onto their region's actor. */
	void PoseExit(bool bRebuilt);
	/** Replace the world and put the player into it. */
	void EnterWorld(yr::World&& Next, int32 NextSeed, const FVector& Where, const FRotator& Look);
	/** The same with one of the later levels (its place in YRPlanKinds); `Saved`: as it was left, else from its start. */
	void EnterPlan(int32 Kind, const FYRMapPtr& Map, int32 NextSeed, const UYRSaveGame* Saved);
	/** Have one of them laid out in the background, so that the way there does not wait for it. */
	void AskForPlan(int32 Kind);
	/** Remove the present level from the world. */
	void DropLevel(bool bKeepActors);
	void PutPlayer(const FVector& Where, const FRotator& Look);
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
	/** What each fixture of a region gives when it burns: which lamps can light anything. */
	TArray<float> FullBrightness(int32 Region) const;
	/** The share of that it gives this moment: failing lamps, and the sag that warns of a change. */
	float LampShare(int32 Region, int32 Fixture) const;
	TArray<float> FixtureBrightness(int32 Region) const;
	/** Lenses and pool lights as the lamps burn this moment, and the sound of a tube striking close by. */
	void UpdateLamps(const yr::Camera2D& Cam);
	APawn* Player() const;

	UPROPERTY() TObjectPtr<UYRCreatures> Creatures;
	/** The player was caught so long ago (s); below 0 for not. */
	double OutFor = -1;

	yr::World World;
	yr::LevelProfile Level;
	TUniquePtr<yr::Director> Director;
	bool bBegun = false;
	/** The level laid out once that is being played; then World is empty and there is no Director. */
	UPROPERTY() TObjectPtr<UYRPlanLevel> Place;
	int32 PlaceKind = -1; // which of YRPlanKinds it is
	TArray<int32> Deeds;  // by level, 0 to 12: in which way it was left, -1 for never; Level 13 shows it
	TFuture<FYRMapPtr> NextMap;
	int32 NextMapSeed = 0, NextMapKind = -1;
	yr::StartInfo Start{};
	int32 Seed = 0;

	FYRWorldTickFunction TickFn;
	UPROPERTY() TObjectPtr<UYRMaterialLibrary> Library;
	UPROPERTY() TMap<int32, TObjectPtr<AYRRegionActor>> Regions;
	/** Released region actors, hidden and kept for reuse (no spawn/destroy churn while streaming). */
	UPROPERTY() TArray<TObjectPtr<AYRRegionActor>> Pool;
	UPROPERTY() TObjectPtr<AActor> Shell;
	UPROPERTY() TObjectPtr<AYRSeamCorridor> Seam;
	double SeamWay = 0;
	/** So far into the corridor one is light enough to hop (m). */
	static constexpr double kHopFromM = 5.0;
	UPROPERTY() TObjectPtr<AYRLightRig> Rig;
	UPROPERTY() TObjectPtr<UAudioComponent> Hum;
	UPROPERTY() TObjectPtr<UAudioComponent> RoomTone;
	UPROPERTY() TObjectPtr<UYRAcoustics> Acoustics;
	UPROPERTY() TObjectPtr<USoundAttenuation> DripRange;
	UPROPERTY() TObjectPtr<APostProcessVolume> PostProcess;
	double NextDrip = 0, NextStrike = 0;

	/** What Level 1's way out is doing, and for how long (s). */
	enum class EExitShow : uint8 { Still, Refusing, Opening, Leaving };
	EExitShow ExitShow = EExitShow::Still;
	double ExitTime = 0;
	FLinearColor LeavingInto = FLinearColor::Black; // what the picture goes to, and comes from
	std::string Tried;             // the number last tried, on the display while it is refused or lets one out
	int32 PressedKey = yr::exitpad::kNone;
	double PressedFor = 0;
	yr::mesh::PadLook ShownPad;    // what is on screen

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
