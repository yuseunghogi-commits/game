// Level 2, the pipe corridors (Core/YRPipes.h), in the game: lamps that can be taken out of their
// holders, and the iron door whose lock lets go when the right one is.
#pragma once

#include "CoreMinimal.h"
#include "Templates/SharedPointer.h"
#include "YRPlanLevel.h"
#include "Core/YRPipes.h"
#include "YRPipeLevel.generated.h"

/** The iron door: its leaf on its hinge, the frame with the lock over it, and the hum of the lock while it holds. */
UCLASS(NotPlaceable)
class YELLOWROOMS_API AYRIronDoor : public AActor
{
	GENERATED_BODY()
public:
	AYRIronDoor();
	void Build(const yr::pipes::Level& Level, const UYRMaterialLibrary* InLibrary);
	/** Show the lock with or without current. */
	void SetHeld(const yr::pipes::Level& Level, bool bHeld);
	/** 0 shut, 1 against the side. It cannot be walked through while it is still in the way. */
	void Swing(double Open);

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Leaf;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Lock;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UYRCollisionSet> LeafCollision;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UAudioComponent> Magnet;
	UPROPERTY() TObjectPtr<USoundAttenuation> Close;
	UPROPERTY() TObjectPtr<const UYRMaterialLibrary> Library;
	double Turn = 0; // degrees when it stands open
};

using FYRPipeMap = TSharedPtr<yr::pipes::Level, ESPMode::ThreadSafe>;

UCLASS()
class YELLOWROOMS_API UYRPipeLevel : public UYRPlanLevel
{
	GENERATED_BODY()
public:
	/** Lay the level out for a seed (about a second). Touches nothing of the engine: may run on any thread. */
	static FYRPipeMap LayOut(uint32 Seed);
	/** The map to play, before Open. */
	void Take(const FYRPipeMap& InMap);
	const FYRPipeMap& GetPipes() const { return Pipes; }
	/** Put back what a saved game had changed; false when it was made on another layout, whose lamps are not these. */
	bool Restore(const UYRSaveGame& From);
	const yr::pipes::Fuses& GetFuses() const { return Fuses; }

	virtual void Open(AYRLightRig* InRig, UYRMaterialLibrary* InLibrary, UAudioComponent* InHum, USoundAttenuation* InRange) override;
	virtual void Close() override;
	virtual void Tick(APawn* Pawn, const yr::Camera2D& Cam, float DeltaSeconds) override;
	virtual FVector StartLocation() const override;
	virtual FRotator StartRotation() const override;
	virtual FString AimHint(const FVector& Eye, const FVector& Look) const override;
	virtual void Use(const FVector& Eye, const FVector& Look) override;
	virtual bool IsPastWayOut(const FVector& Where) const override;
	virtual void Save(UYRSaveGame& Into) const override;
	virtual FString DebugText() const override;

protected:
	virtual yr::mesh::ChunkBuild BuildChunk(int32 Chunk) const override;
	virtual float LampPower(int32 Lamp) const override;

private:
	int32 AimedLamp(const FVector& Eye, const FVector& Look) const;

	FYRPipeMap Pipes;
	yr::pipes::Fuses Fuses;
	UPROPERTY() TObjectPtr<AYRIronDoor> Door;
	double DoorOpen = 0; // 0 shut, 1 open
};
