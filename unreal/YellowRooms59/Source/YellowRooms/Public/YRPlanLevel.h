// A level laid out once from its seed on a large map whose walls stand at any angle (Core/YRPlan.h),
// from Level 2 on. The world subsystem runs one of these in place of its region world.
//
//   yr::plan::Plan --> chunk meshes and turned boxes --> AYRPlanChunk (streamed round the player)
//   yr::plan::LampField, yr::AssignLights -----------> AYRLightRig (the lamps that matter)
//
// What is particular to one level (its shapes, its way out, what can be changed in it) is in a
// class of its own: UYRPipeLevel.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "UObject/Object.h"
#include "Core/YRPlan.h"
#include "Core/YRPlanLight.h"
#include "Core/YRSense.h"
#include "Mesh/YRPipeMesh.h"
#include "YRPlanLevel.generated.h"

class AYRLightRig;
class UAudioComponent;
class UProceduralMeshComponent;
class USoundAttenuation;
class UYRCollisionSet;
class UYRMaterialLibrary;
class UYRSaveGame;

/** One 20 m chunk of the map: its surfaces, its collision and its lamps' tubes. Fixed components, reused from a pool. */
UCLASS(NotPlaceable)
class YELLOWROOMS_API AYRPlanChunk : public AActor
{
	GENERATED_BODY()
public:
	AYRPlanChunk();
	void Show(const yr::mesh::ChunkBuild& Built, const UYRMaterialLibrary* Library);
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

	/** The tubes of one colour as uploaded, kept to update their brightness alone. */
	struct FTubes
	{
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
	float Lumens = 3000.f, RadiusCm = 900.f, BounceFraction = 0.3f, MinUnshadowedCm = 200.f, HumVolume = 0.12f;
	double SightM = 40.0;
	FLinearColor Cold = FLinearColor::White, Warm = FLinearColor::White, Floor = FLinearColor::White;
};

UCLASS()
class YELLOWROOMS_API UYRPlanLevel : public UObject
{
	GENERATED_BODY()
public:
	/** Put the ground down and start. The map must have been handed over (each level has its own way). */
	virtual void Open(AYRLightRig* InRig, UYRMaterialLibrary* InLibrary, UAudioComponent* InHum, USoundAttenuation* InRange);
	/** Remove everything that was put into the world. */
	virtual void Close();
	/** Build what lies within `WithinM` of a point now: walls exist, with collision, before the player does. The rest follows a chunk per frame. */
	void Prepare(const FVector& Where, double WithinM);
	/** Each frame, after any teleport: stream, follow the lamps, choose the lights, make the sounds. */
	virtual void Tick(APawn* Pawn, const yr::Camera2D& Cam, float DeltaSeconds);

	virtual FVector StartLocation() const { return FVector::ZeroVector; }
	virtual FRotator StartRotation() const { return FRotator::ZeroRotator; }
	/** What could be done with what is being looked at, for the bottom of the screen; empty for nothing. */
	virtual FString AimHint(const FVector& Eye, const FVector& Look) const { return FString(); }
	virtual void Use(const FVector& Eye, const FVector& Look) {}
	/** Has the player left by the way out? */
	virtual bool IsPastWayOut(const FVector& Where) const { return false; }
	virtual void Save(UYRSaveGame& Into) const {}
	virtual FString DebugText() const;

	const yr::plan::Plan* GetMap() const { return Map; }
	/** Choose the lights anew this frame (after a teleport). */
	void LookAgain() { LightTimer = 1.0; }
	float LastStreamingMs = 0, LastLightingMs = 0, LastBuildMs = 0;
	int32 Builds = 0;

protected:
	virtual yr::mesh::ChunkBuild BuildChunk(int32 Chunk) const { return yr::mesh::ChunkBuild(); }
	/** What a lamp gives when it burns, 0 to 1; 0 for one without current. */
	virtual float LampPower(int32 Lamp) const { return 1.f; }
	/** Current was cut or came back somewhere: ask for every lamp's power again. */
	void PowerChanged();
	void Rebuild(int32 Chunk);

	const yr::plan::Plan* Map = nullptr;
	FYRPlanLook Style;
	double Time = 0; // s since the level was entered: the lamps keep time by it

	UPROPERTY() TObjectPtr<AYRLightRig> Rig;
	UPROPERTY() TObjectPtr<UYRMaterialLibrary> Library;
	UPROPERTY() TObjectPtr<UAudioComponent> Hum;
	UPROPERTY() TObjectPtr<USoundAttenuation> Range;

private:
	void Stream(double X, double Z, int32 Budget, double MustM);
	void UpdateLamps(const yr::Camera2D& Cam);
	void UpdateLights(const yr::Camera2D& Cam, float DeltaSeconds);
	void Noises(const yr::Camera2D& Cam);

	UPROPERTY() TObjectPtr<AActor> Ground;
	UPROPERTY() TMap<int32, TObjectPtr<AYRPlanChunk>> Chunks;
	UPROPERTY() TArray<TObjectPtr<AYRPlanChunk>> Pool;
	/** Chunks to have, the most urgent first; worked out again when the player has moved a metre. */
	TArray<int32> Wanted;
	TMap<int32, double> LastWanted;
	yr::plan::P2 AskedAt;
	bool bAsked = false;

	yr::plan::LampField Field;
	std::vector<float> Power, Burning; // by lamp
	double LightTimer = 0;
	TArray<uint64> SlotLamp;
	TArray<int32> Pending; // lamps whose light is to be worked out, the nearest last
	double NextStrike = 0, NextDrip = 0, NextKnock = 0;
};
