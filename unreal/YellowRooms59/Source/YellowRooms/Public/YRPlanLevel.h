// A level laid out once from its seed on a large map whose walls stand at any angle (Core/YRPlan.h),
// from Level 2 on. The world subsystem runs one of these in place of its region world.
//
//   yr::plan::Plan --> chunk meshes and turned boxes --> AYRPlanChunk (streamed round the player)
//   yr::plan::LampField, yr::AssignLights -----------> AYRLightRig (the lamps that matter)
//
// What is particular to one level (its shapes, its way out, what can be changed in it) is in a
// class of its own: UYRPipeLevel, UYRHotelLevel, UYRSchoolLevel, UYRMallLevel, UYRSuburbLevel, UYRPoolsLevel, UYRCourtLevel.
// UYRDriftLevel (Level 0.5) has neither a plan nor chunks and replaces all of it but the frame.
#pragma once

#include <map>
#include <memory>

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Templates/Function.h"
#include "Templates/SharedPointer.h"
#include "UObject/Object.h"
#include "Core/YRGenerate.h"
#include "Core/YRPlan.h"
#include "Core/YRPlanLight.h"
#include "Core/YRSense.h"
#include "Mesh/YRPlanMesh.h"
#include "YRPlanLevel.generated.h"

class AExponentialHeightFog;
class AYRLightRig;
class UAudioComponent;
class UProceduralMeshComponent;
class USoundAttenuation;
class USoundBase;
class UYRCollisionSet;
class UYRMaterialLibrary;
class UYRSaveGame;

/** A level laid out, whichever it is: made on any thread, played as often as wanted. */
struct FYRMap { virtual ~FYRMap() = default; };
template <class TLevel> struct TYRMap final : FYRMap { TLevel Level; };
using FYRMapPtr = TSharedPtr<FYRMap, ESPMode::ThreadSafe>;

/** Lay a level out for a seed (about a second). Touches nothing of the engine: may run on any thread. */
template <class TLevel> FYRMapPtr YRLayOut(uint32 Seed, bool (*Build)(TLevel&, uint32_t))
{
	TSharedPtr<TYRMap<TLevel>, ESPMode::ThreadSafe> Made = MakeShared<TYRMap<TLevel>, ESPMode::ThreadSafe>();
	// a seed without a valid layout is rare; the next ones follow from it, so a save finds the same map
	for (uint32 Try = 0; Try < 8; ++Try)
		if (Build(Made->Level, Seed + Try * 7919u)) return Made;
	return nullptr;
}

/** The work of building one chunk. It has its own copy of all that can change in the level, so any thread may do it. */
using FYRChunkJob = TFunction<yr::mesh::ChunkBuild()>;
struct FYRChunkReady; // a chunk built, as the engine's arrays
struct FYRChunkWork;  // what a level's workers hand in

/** One 20 m chunk of the map: its surfaces, its collision and its lamps' tubes. Fixed components, reused from a pool. */
UCLASS(NotPlaceable)
class YELLOWROOMS_API AYRPlanChunk : public AActor
{
	GENERATED_BODY()
public:
	AYRPlanChunk();
	void Show(const FYRChunkReady& Made, const UYRMaterialLibrary* Library);
	/** The same for one built just now. */
	void Show(yr::mesh::ChunkBuild Built, const UYRMaterialLibrary* Library);
	/** How bright each lamp of the map burns (0..1, by its number); only this chunk's are looked at. */
	void ShowLamps(const std::vector<float>& Brightness);
	/** Hide it and give back what it holds. */
	void Park();
	int32 GetChunk() const { return Chunk; }
	int32 NumCollisionBoxes() const;
	int32 NumOwnedComponents() const;

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Surfaces;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UYRCollisionSet> Collision;
	int32 Chunk = -1;

	/** The lamps' glass of one colour as uploaded, kept to update their brightness alone. */
	struct FTubes
	{
		int32 Section = 0; // its surface
		yr::mesh::Buffer Mesh;
		std::vector<yr::mesh::LensRef> Lamps;
		TArray<FVector> V, N;
		TArray<FVector2D> UV0, UV1;
		std::vector<float> Shown; // by place in Lamps
	};
	FTubes Tubes[2]; // cold, warm
};

/** How the lamps of a level burn and what they light. */
struct FYRPlanLook
{
	float Lumens = 3000.f, RadiusCm = 900.f, BounceFraction = 0.3f, MinUnshadowedCm = 200.f, AmbientLux = 45.f;
	float RealGain = 1.f, RealFill = 0.35f; // with real light (YRRealLight.h): on Lumens and on AmbientLux
	float RealStops = 0.f;      // and so much less for the camera
	double RiseM = 0.05;        // its lamps with a glass shade (HasGlass) light the ceiling from this far above their middle
	float HumVolume = 0.12f, RoomVolume = 0.7f;
	float WhiteTemp = 6500.f;   // the camera's
	double SightM = 40.0;
	bool bOpenAir = false;      // under the sky: what lies within sight is all kept built, for it is seen over the walls
	float MistPerM = 0.f;       // how fast things are lost in the mist (share per metre, at the ground); 0 for none
	float MistHalfM = 10.f;     // it is half as thick this much higher up
	FLinearColor Mist = FLinearColor::Black; // how bright it is by itself (cd/m2)
	bool bOwnLight = false;     // its light comes with its meshes: the engine lights nothing (Level 0.5)
	float ExposureEV100 = 0.f;  // of the camera; 0: as in the settings
	double DropM = 0.03;        // the light hangs this far below the middle of its lamp
	FVector2D SourceCm = FVector2D(116.0, 8.0);
	FLinearColor Cold = FLinearColor::White, Warm = FLinearColor::White, Floor = FLinearColor::White, Ambient = FLinearColor::White;
};

/**
 * A door that opens, and what belongs to it: the leaf on its hinge with its collision, and two fixtures
 * that show another state now and then. The way out of a level; and the wall there is in its place while there is none.
 */
UCLASS(NotPlaceable)
class YELLOWROOMS_API AYRPlanDoor : public AActor
{
	GENERATED_BODY()
public:
	AYRPlanDoor();
	void Build(const yr::mesh::DoorLeaf& Built, const UYRMaterialLibrary* InLibrary);
	/** No leaf, only fixtures: something that shows another state now and then. */
	void Furnish(const UYRMaterialLibrary* InLibrary) { Library = InLibrary; }
	/** Show fixture 0 or 1 as this. */
	void Fit(int32 Which, const yr::mesh::Piece& Piece);
	/** What stands there while there is no door. */
	void Wall(const yr::mesh::ChunkBuild& Built);
	/** No door, only that wall; or the door. */
	void Hide(bool bHide);
	/** 0 shut, 1 against the side. It cannot be walked through while it is still in the way. */
	void Swing(double Open);

protected:
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Leaf;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Fixture0;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Fixture1;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UYRCollisionSet> LeafCollision;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Front;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UYRCollisionSet> FrontCollision;
	UPROPERTY() TObjectPtr<const UYRMaterialLibrary> Library;
	double Turn = 0; // degrees when it stands open
};

UCLASS()
class YELLOWROOMS_API UYRPlanLevel : public UObject
{
	GENERATED_BODY()
public:
	/** The map to play, before Open. */
	virtual void Take(const FYRMapPtr& InMap) { Held = InMap; }
	const FYRMapPtr& GetHeld() const { return Held; }
	/** In which ways the player left the levels before, by number, -1 for one never left; after Take. */
	virtual void Remember(const TArray<int32>& Deeds) {}
	/** In which way the player leaves this one; asked when its way out has been taken. */
	virtual int32 Deed() const { return 0; }
	/** Put back what a saved game had changed, after Take; false when it was made on another layout. */
	virtual bool Restore(const UYRSaveGame& From) { return false; }
	const FYRPlanLook& GetStyle() const { return Style; }
	/** Put the ground down and start. */
	virtual void Open(AYRLightRig* InRig, UYRMaterialLibrary* InLibrary, UAudioComponent* InHum, USoundAttenuation* InRange);
	/** Remove everything that was put into the world. */
	virtual void Close();
	/** Build what lies within `WithinM` of a point now: walls exist, with collision, before the player does. The rest is built by other threads and put up a chunk per frame. */
	virtual void Prepare(const FVector& Where, double WithinM);
	/** Each frame, after any teleport: stream, follow the lamps, choose the lights, make the sounds. */
	virtual void Tick(APawn* Pawn, const yr::Camera2D& Cam, float DeltaSeconds);

	/** The level itself moves the player and turns the view (Level 0.5): its Tick does, and the engine's own movement rests. */
	virtual bool MovesPlayer() const { return false; }
	/** There: put the pawn and the view where they belong. */
	virtual void PosePlayer(APawn* Pawn) const {}

	virtual FVector StartLocation() const { return FVector::ZeroVector; }
	virtual FRotator StartRotation() const { return FRotator::ZeroRotator; }
	/** What could be done with what is being looked at, for the bottom of the screen; empty for nothing. */
	virtual FString AimHint(const FVector& Eye, const FVector& Look) const { return FString(); }
	virtual void Use(const FVector& Eye, const FVector& Look) {}
	/** The player is to stand somewhere else from this moment on; asked each frame before anything looks round. */
	virtual bool TakesElsewhere(yr::plan::Pose& To) { return false; }
	/** The way out stands open: the next level is made ready. */
	virtual bool IsWayOutOpen() const { return false; }
	/** Has the player left by it? */
	virtual bool IsPastWayOut(const FVector& Where) const { return false; }
	virtual void Save(UYRSaveGame& Into) const {}
	virtual FString DebugText() const;

	/** How to build a chunk of the map as it is at the moment. */
	virtual FYRChunkJob ChunkWork(int32 Chunk) const { return [] { return yr::mesh::ChunkBuild(); }; }
	yr::mesh::ChunkBuild BuildChunk(int32 Chunk) const { return ChunkWork(Chunk)(); }
	const yr::plan::Plan* GetMap() const { return Map; }
	/** Choose the lights anew this frame (after a teleport). */
	void LookAgain() { LightTimer = 1.0; }
	/** What a lamp gives while it burns; 0 without current. */
	float GivesNow(int32 Lamp) const { return Power.size() > static_cast<size_t>(Lamp) ? Power[static_cast<size_t>(Lamp)] : 0.f; }
	/** Does it lie so flat that one walks over it? */
	virtual bool WalksOver(const yr::plan::Prop& Prop) const { return false; }
	/** How high the floor is there (m), and whether there is water over it. */
	virtual double FloorAt(yr::plan::P2 At) const { return 0.0; }
	virtual bool IsWet(yr::plan::P2 At) const { return false; }
	/** The sound of a step there, where the floor is not the level's usual one (YRAcoustics); else null. */
	virtual const TCHAR* StepAt(yr::plan::P2 At) const { return nullptr; }
	float LastStreamingMs = 0, LastLightingMs = 0, LastBuildMs = 0;
	int32 Builds = 0;

protected:
	/** What lies under the whole map: a floor at 0, where a level has no other. */
	virtual std::vector<yr::mesh::TurnedBox> GroundBoxes() const;
	/** What a lamp gives when it burns, 0 to 1; 0 for one without current. */
	virtual float LampPower(int32 Lamp) const { return 1.f; }
	/** The share of that it gives at this moment. */
	virtual float LampNow(int32 Lamp) const;
	/** How large it is (cm, along its length and across). */
	virtual FVector2D LampSize(int32 Lamp) const { return Style.SourceCm; }
	/** Lit only as far as the others leave a light for it, while there are few (without real light). */
	virtual bool GivesWay(int32 Lamp) const { return false; }
	/** Does it hang in a shade of glass, and light what is above it too? */
	virtual bool HasGlass(int32 Lamp) const { return false; }
	/** The colour of its light. */
	virtual FLinearColor LampColour(int32 Lamp) const { return Map->lamps[static_cast<size_t>(Lamp)].warm ? Style.Warm : Style.Cold; }
	/** Its light goes over the walls round it: it counts wherever it is within sight. */
	virtual bool GoesOver(int32 Lamp) const { return false; }
	/** What is heard of a lamp close by that comes on again; none for null. */
	virtual USoundBase* StrikeSound() const;
	/** What is heard now and then somewhere about. */
	virtual void Noises(const yr::Camera2D& Cam) {}
	/** One such sound, `From` to `To` metres off, unless that is in the solid. */
	void Somewhere(const yr::Camera2D& Cam, double From, double To, double Height, USoundBase* Sound, float Volume);
	/** Current was cut or came back somewhere: ask for every lamp's power again. */
	void PowerChanged();
	/** Something chunks are built from is different from now on: what is being built, or waits to be put up, is out of date. */
	void StateChanged();
	/** Build a chunk anew, if it is up. The old one stays until the new one is ready, some frames later. */
	void Renew(int32 Chunk);
	/** How many of those are still to come. */
	int32 NumRenewing() const { return Renewing.Num(); }
	/** How many chunks may be put up in this frame. */
	virtual int32 ShowsNow(float DeltaSeconds) const;
	bool IsUp(int32 Chunk) const { return Chunks.Contains(Chunk); }
	/** Every chunk that is up. */
	TArray<int32> ChunksUp() const { TArray<int32> Up; Chunks.GetKeys(Up); return Up; }

	FYRMapPtr Held;
	const yr::plan::Plan* Map = nullptr; // Held's
	FYRPlanLook Style;
	double Time = 0; // s since the level was entered: the lamps keep time by it

	UPROPERTY() TObjectPtr<AYRLightRig> Rig;
	UPROPERTY() TObjectPtr<UYRMaterialLibrary> Library;
	UPROPERTY() TObjectPtr<UAudioComponent> Hum;
	UPROPERTY() TObjectPtr<USoundAttenuation> Range;

private:
	/** Which chunks to have from here, the most urgent first. */
	void Want(double X, double Z);
	void Stream(double X, double Z, int32 Budget, double MustM);
	/** Take in what the workers have done. */
	void Collect();
	/** Have a worker build it, if one is free. */
	void Ask(int32 Chunk);
	void Put(int32 Chunk, const FYRChunkReady& Made);
	void Drop(int32 Chunk);
	void UpdateLamps(const yr::Camera2D& Cam);
	void UpdateLights(const yr::Camera2D& Cam, float DeltaSeconds);

	UPROPERTY() TObjectPtr<AActor> Ground;
	UPROPERTY() TObjectPtr<AExponentialHeightFog> Mist;
	UPROPERTY() TMap<int32, TObjectPtr<AYRPlanChunk>> Chunks;
	UPROPERTY() TArray<TObjectPtr<AYRPlanChunk>> Pool;
	/** Chunks to have, the most urgent first; worked out again when the player has moved a metre. */
	TArray<int32> Wanted;
	TMap<int32, double> LastWanted;
	std::shared_ptr<FYRChunkWork> Work; // the workers' too: what one hands in when the level is gone goes with it
	std::map<int32, std::shared_ptr<const FYRChunkReady>> Ready; // built, not up yet
	TMap<int32, int32> Asked; // being built, and as the level was in which edition
	TSet<int32> Renewing;
	int32 Edition = 0;
	yr::plan::P2 AskedAt;
	bool bAsked = false;

	yr::plan::LampField Field;
	std::vector<float> Power, Burning; // by lamp
	double LightTimer = 0;
	TArray<uint64> SlotLamp;
	TArray<int32> Pending; // lamps whose light is to be worked out, the nearest last
	double NextStrike = 0;
};

/** The levels of this kind: from Level 2 on in the order they are played, then Level 0.5, which lies between the first two (YRDriftKind). EYRStartLevel has the same order. */
struct FYRPlanKind
{
	const TCHAR* Id;       // as saves name it
	const TCHAR* Name;     // as the player reads it
	yr::Layout Layout;     // which surfaces and sounds it uses
	UClass* (*Class)();
	FYRMapPtr (*LayOut)(uint32 Seed);
};
const TArray<FYRPlanKind>& YRPlanKinds();
inline int32 YRDriftKind() { return YRPlanKinds().Num() - 1; }
