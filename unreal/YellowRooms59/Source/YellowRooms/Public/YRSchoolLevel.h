// Level 4, Starling Lane School (Core/YRSchool.h), in the game: stairs that are at one corridor's end or another,
// wherever the bell is heard, until they are left out of sight.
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
	virtual bool IsWayOutOpen() const override { return Bell.seen; }
	virtual bool IsPastWayOut(const FVector& Where) const override;
	virtual void Save(UYRSaveGame& Into) const override;
	virtual FString DebugText() const override;
	virtual FYRChunkJob ChunkWork(int32 Chunk) const override;

protected:
	virtual float LampPower(int32 Lamp) const override;
	virtual const TCHAR* StepAt(yr::plan::P2 At) const override;
	virtual FVector2D LampSize(int32 Lamp) const override;
	virtual bool HasGlass(int32 Lamp) const override;
	virtual FLinearColor LampColour(int32 Lamp) const override;
	virtual USoundBase* StrikeSound() const override { return nullptr; }

private:
	/** Show the stairs where they are, and wall at the other ends. */
	void ShowStairs();
	/** The children and the organ: nearer to whoever stands still. */
	void Listen(const yr::Camera2D& Cam, float DeltaSeconds);

	const yr::school::Level* School = nullptr; // in what the base holds
	yr::school::Bell Bell;
	yr::school::Sun Sun; // it has not moved since the clock stopped
	/** One for each corridor's end: the wall there, or what frames the stairs, and the clock. */
	UPROPERTY() TArray<TObjectPtr<AYRPlanDoor>> Ends;
	UPROPERTY() TObjectPtr<AYRPlanDoor> Clock;
	UPROPERTY() TObjectPtr<USoundAttenuation> Afar;
	UPROPERTY() TArray<TObjectPtr<UAudioComponent>> Voices;
	yr::plan::P2 Stood;
	double Still = 0, Hush = 0; // s without a step; how near the voices are, 0 to 1
};
