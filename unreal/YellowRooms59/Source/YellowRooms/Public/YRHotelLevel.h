// Level 3, the Lily Bell Inn (Core/YRHotel.h), in the game: lamps that can be put out and pictures that can
// be tilted, somebody who puts them right again, and a door whose bolt hangs on a lever far away.
#pragma once

#include "CoreMinimal.h"
#include "YRPlanLevel.h"
#include "Core/YRHotel.h"
#include "YRHotelLevel.generated.h"

UCLASS()
class YELLOWROOMS_API UYRHotelLevel : public UYRPlanLevel
{
	GENERATED_BODY()
public:
	static FYRMapPtr LayOut(uint32 Seed) { return YRLayOut<yr::hotel::Level>(Seed, &yr::hotel::Build); }
	static const yr::hotel::Level& In(const FYRMapPtr& Made) { return static_cast<const TYRMap<yr::hotel::Level>&>(*Made).Level; }

	virtual void Take(const FYRMapPtr& InMap) override;
	virtual bool Restore(const UYRSaveGame& From) override;
	virtual void Open(AYRLightRig* InRig, UYRMaterialLibrary* InLibrary, UAudioComponent* InHum, USoundAttenuation* InRange) override;
	virtual void Close() override;
	virtual void Tick(APawn* Pawn, const yr::Camera2D& Cam, float DeltaSeconds) override;
	virtual FVector StartLocation() const override;
	virtual FRotator StartRotation() const override;
	virtual FString AimHint(const FVector& Eye, const FVector& Look) const override;
	virtual void Use(const FVector& Eye, const FVector& Look) override;
	virtual bool IsWayOutOpen() const override { return yr::hotel::DoorFree(Keeper); }
	virtual bool IsPastWayOut(const FVector& Where) const override;
	virtual void Save(UYRSaveGame& Into) const override;
	virtual FString DebugText() const override;
	virtual FYRChunkJob ChunkWork(int32 Chunk) const override;
	virtual bool WalksOver(const yr::plan::Prop& Prop) const override { return Prop.kind == static_cast<int>(yr::hotel::Thing::Rug); }

protected:
	virtual float LampPower(int32 Lamp) const override;
	virtual const TCHAR* StepAt(yr::plan::P2 At) const override;
	virtual FVector2D LampSize(int32 Lamp) const override;
	virtual bool HasGlass(int32 Lamp) const override { return true; }
	virtual USoundBase* StrikeSound() const override { return nullptr; } // its lamps burn steadily until somebody touches them

private:
	/** A thing was put out of order or right: show it, and let it be heard where it is. */
	void Changed(int32 Thing);
	void PoseDoor(float DeltaSeconds, const yr::Camera2D& Cam);

	const yr::hotel::Level* Inn = nullptr; // in what the base holds
	yr::hotel::Keeper Keeper;
	UPROPERTY() TObjectPtr<AYRPlanDoor> Door;
	UPROPERTY() TArray<TObjectPtr<UAudioComponent>> Music;
	double Bolt = 0, DoorOpen = 0, Over = 0; // the bolt drawn, the leaf open, the lever over: 0 to 1
	int32 ShownWaiting = -1;                 // bulbs over the lever
};
