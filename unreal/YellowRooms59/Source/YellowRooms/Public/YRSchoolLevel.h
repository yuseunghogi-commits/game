// Level 4, Starling Lane School (Core/YRSchool.h), in the game: a clock whose hands take the sun with them, and two
// shutters at the end of a corridor that open when lessons are over.
#pragma once

#include "CoreMinimal.h"
#include "YRPlanLevel.h"
#include "Core/YRSchool.h"
#include "YRSchoolLevel.generated.h"

UCLASS()
class YELLOWROOMS_API UYRSchoolLevel : public UYRPlanLevel
{
	GENERATED_BODY()
public:
	static FYRMapPtr LayOut(uint32 Seed) { return YRLayOut<yr::school::Level>(Seed, &yr::school::Build); }
	static const yr::school::Level& In(const FYRMapPtr& Made) { return static_cast<const TYRMap<yr::school::Level>&>(*Made).Level; }

	virtual void Take(const FYRMapPtr& InMap) override;
	virtual bool Restore(const UYRSaveGame& From) override;
	virtual void Open(AYRLightRig* InRig, UYRMaterialLibrary* InLibrary, UAudioComponent* InHum, USoundAttenuation* InRange) override;
	virtual void Close() override;
	virtual void Tick(APawn* Pawn, const yr::Camera2D& Cam, float DeltaSeconds) override;
	virtual FVector StartLocation() const override;
	virtual FRotator StartRotation() const override;
	virtual FString AimHint(const FVector& Eye, const FVector& Look) const override;
	virtual void Use(const FVector& Eye, const FVector& Look) override;
	virtual bool IsWayOutOpen() const override { return Works.open; }
	virtual bool IsPastWayOut(const FVector& Where) const override;
	virtual void Save(UYRSaveGame& Into) const override;
	virtual FString DebugText() const override;
	virtual yr::mesh::ChunkBuild BuildChunk(int32 Chunk) const override;

protected:
	virtual float LampPower(int32 Lamp) const override;
	virtual FVector2D LampSize(int32 Lamp) const override;
	virtual bool HasGlass(int32 Lamp) const override;
	virtual FLinearColor LampColour(int32 Lamp) const override;
	virtual USoundBase* StrikeSound() const override { return nullptr; }

private:
	/** The sun, the windows and the sky as they are at that time of day. */
	void SetTime(double Minutes);
	void TickClock(float DeltaSeconds, const yr::Camera2D& Cam);
	/** The children and the organ: nearer to whoever stands still, gone when school is out. */
	void Listen(const yr::Camera2D& Cam, float DeltaSeconds);

	const yr::school::Level* School = nullptr; // in what the base holds
	yr::school::Clockwork Works;
	yr::school::Sun Sun;
	double SunTime = -1, ShownHands = -1;
	/** One actor for each shutter; the first one's fixture is the clock. */
	UPROPERTY() TObjectPtr<AYRPlanDoor> Doors[2];
	UPROPERTY() TArray<TObjectPtr<UAudioComponent>> Voices;
	double DoorOpen = 0;
	/** Chunks whose wall clocks still show another time: one a frame is put right. */
	TArray<int32> Stale;
	int32 Strokes = 0;
	double NextStroke = 0;
	yr::plan::P2 Stood;
	double Still = 0, Hush = 0; // s without a step; how near the voices are, 0 to 1
};
