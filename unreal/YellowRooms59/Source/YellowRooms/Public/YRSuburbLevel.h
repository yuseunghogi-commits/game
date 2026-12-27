// Level 6, Fennel Rise (Core/YRSuburb.h), in the game: a night out of doors. Two houses that look the same are one:
// what is done to the letter box of the one happens to the other's, and so it is with their front doors.
#pragma once

#include "CoreMinimal.h"
#include "YRPlanLevel.h"
#include "Core/YRSuburb.h"
#include "YRSuburbLevel.generated.h"

UCLASS()
class YELLOWROOMS_API UYRSuburbLevel : public UYRPlanLevel
{
	GENERATED_BODY()
public:
	static FYRMapPtr LayOut(uint32 Seed) { return YRLayOut<yr::suburb::Level>(Seed, &yr::suburb::Build); }
	static const yr::suburb::Level& In(const FYRMapPtr& Made) { return static_cast<const TYRMap<yr::suburb::Level>&>(*Made).Level; }

	virtual void Take(const FYRMapPtr& InMap) override;
	virtual bool Restore(const UYRSaveGame& From) override;
	virtual void Open(AYRLightRig* InRig, UYRMaterialLibrary* InLibrary, UAudioComponent* InHum, USoundAttenuation* InRange) override;
	virtual void Close() override;
	virtual void Tick(APawn* Pawn, const yr::Camera2D& Cam, float DeltaSeconds) override;
	virtual FVector StartLocation() const override;
	virtual FRotator StartRotation() const override;
	virtual FString AimHint(const FVector& Eye, const FVector& Look) const override;
	virtual void Use(const FVector& Eye, const FVector& Look) override;
	virtual bool IsWayOutOpen() const override { return State.unlatched; }
	virtual bool IsPastWayOut(const FVector& Where) const override;
	virtual void Save(UYRSaveGame& Into) const override;
	virtual FString DebugText() const override;
	virtual FYRChunkJob ChunkWork(int32 Chunk) const override;

protected:
	virtual float LampPower(int32 Lamp) const override;
	virtual const TCHAR* StepAt(yr::plan::P2 At) const override;
	virtual FVector2D LampSize(int32 Lamp) const override;
	virtual FLinearColor LampColour(int32 Lamp) const override;
	virtual bool GoesOver(int32 Lamp) const override;
	virtual void Noises(const yr::Camera2D& Cam) override;

private:
	/** The flags of the letter boxes about, in one mesh: made again when the player has gone on a little, or one moves. */
	void PoseFlags(const yr::Camera2D& Cam, float DeltaSeconds);
	void PoseDoors(float DeltaSeconds);
	void Listen(const yr::Camera2D& Cam, float DeltaSeconds);
	void Play(const TCHAR* Name, const yr::suburb::V3& At, float Volume, float Pitch = 1.f) const;
	yr::suburb::V3 DoorOf(int32 House) const;

	const yr::suburb::Level* Estate = nullptr; // in what the base holds
	yr::suburb::State State;
	/** The front door the next place lies behind, and its other half; the flags belong to the first. */
	UPROPERTY() TObjectPtr<AYRPlanDoor> Doors[2];
	/** The night, and a musical box in each half of the one house. */
	UPROPERTY() TArray<TObjectPtr<UAudioComponent>> Voices;
	UPROPERTY() TObjectPtr<USoundAttenuation> Far;
	std::vector<double> Up;     // by letter box: how far up its flag stands
	std::vector<int> Boxes;     // whose flags are shown
	yr::plan::P2 FlagsAt;
	bool bFlags = false;        // they are up to date
	double DoorsOpen = 0, Tried = 0; // s until a door can be tried again
	int32 KnockAt = -1;         // the house in which a knock is due, when
	double KnockIn = 0, NextNoise = 0;
	float Night = 1.f;          // how loud it is
};
