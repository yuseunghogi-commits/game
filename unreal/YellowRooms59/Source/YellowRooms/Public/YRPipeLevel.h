// Level 2, the pipe corridors (Core/YRPipes.h), in the game: lamps that can be taken out of their
// holders, and the iron door whose lock lets go when the right one is.
#pragma once

#include "CoreMinimal.h"
#include "YRPlanLevel.h"
#include "Core/YRPipes.h"
#include "YRPipeLevel.generated.h"

/** The iron door: its leaf on its hinge, the frame with the lock over it, and the hum of the lock while it holds. */
UCLASS(NotPlaceable)
class YELLOWROOMS_API AYRIronDoor : public AYRPlanDoor
{
	GENERATED_BODY()
public:
	AYRIronDoor();
	void Build(const yr::pipes::Level& Level, const UYRMaterialLibrary* InLibrary);
	/** Show the lock with or without current. */
	void SetHeld(const yr::pipes::Level& Level, bool bHeld);

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UAudioComponent> Magnet;
	UPROPERTY() TObjectPtr<USoundAttenuation> Close;
};

UCLASS()
class YELLOWROOMS_API UYRPipeLevel : public UYRPlanLevel
{
	GENERATED_BODY()
public:
	static FYRMapPtr LayOut(uint32 Seed) { return YRLayOut<yr::pipes::Level>(Seed, &yr::pipes::Build); }
	static const yr::pipes::Level& In(const FYRMapPtr& Made) { return static_cast<const TYRMap<yr::pipes::Level>&>(*Made).Level; }
	const yr::pipes::Fuses& GetFuses() const { return Fuses; }

	virtual void Take(const FYRMapPtr& InMap) override;
	virtual bool Restore(const UYRSaveGame& From) override;
	virtual void Open(AYRLightRig* InRig, UYRMaterialLibrary* InLibrary, UAudioComponent* InHum, USoundAttenuation* InRange) override;
	virtual void Close() override;
	virtual void Tick(APawn* Pawn, const yr::Camera2D& Cam, float DeltaSeconds) override;
	virtual FVector StartLocation() const override;
	virtual FRotator StartRotation() const override;
	virtual FString AimHint(const FVector& Eye, const FVector& Look) const override;
	virtual void Use(const FVector& Eye, const FVector& Look) override;
	virtual bool IsWayOutOpen() const override;
	virtual bool IsPastWayOut(const FVector& Where) const override;
	virtual void Save(UYRSaveGame& Into) const override;
	virtual FString DebugText() const override;
	virtual yr::mesh::ChunkBuild BuildChunk(int32 Chunk) const override;

protected:
	virtual float LampPower(int32 Lamp) const override;
	virtual void Noises(const yr::Camera2D& Cam) override;

private:
	int32 AimedLamp(const FVector& Eye, const FVector& Look) const;

	const yr::pipes::Level* Pipes = nullptr; // in what the base holds
	yr::pipes::Fuses Fuses;
	UPROPERTY() TObjectPtr<AYRIronDoor> Door;
	double DoorOpen = 0; // 0 shut, 1 open
	double NextDrip = 8.0, NextKnock = 20.0;
};
