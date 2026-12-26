// Level 7, Marram Baths (Core/YRPools.h), in the game: tiled halls under water. Nothing in it can be used or changed:
// the ripples show where they come from, and there the steps lead on, down into the water.
#pragma once

#include "CoreMinimal.h"
#include "YRPlanLevel.h"
#include "Core/YRPools.h"
#include "YRPoolsLevel.generated.h"

UCLASS()
class YELLOWROOMS_API UYRPoolsLevel : public UYRPlanLevel
{
	GENERATED_BODY()
public:
	static FYRMapPtr LayOut(uint32 Seed) { return YRLayOut<yr::pools::Level>(Seed, &yr::pools::Build); }
	static const yr::pools::Level& In(const FYRMapPtr& Made) { return static_cast<const TYRMap<yr::pools::Level>&>(*Made).Level; }

	virtual void Take(const FYRMapPtr& InMap) override;
	virtual bool Restore(const UYRSaveGame& From) override;
	virtual void Open(AYRLightRig* InRig, UYRMaterialLibrary* InLibrary, UAudioComponent* InHum, USoundAttenuation* InRange) override;
	virtual void Close() override;
	virtual void Tick(APawn* Pawn, const yr::Camera2D& Cam, float DeltaSeconds) override;
	virtual FVector StartLocation() const override;
	virtual FRotator StartRotation() const override;
	/** Nothing shuts it: what follows is made ready when the player comes near. */
	virtual bool IsWayOutOpen() const override { return bNear; }
	virtual bool IsPastWayOut(const FVector& Where) const override;
	virtual void Save(UYRSaveGame& Into) const override;
	virtual FString DebugText() const override;
	virtual FYRChunkJob ChunkWork(int32 Chunk) const override;
	virtual double FloorAt(yr::plan::P2 At) const override { const double H = Baths ? Baths->FloorHeight(At) : 0.0; return H < 100 ? H : 0.0; }
	virtual bool IsWet(yr::plan::P2 At) const override { return Baths && Baths->Wet(At); }

protected:
	virtual std::vector<yr::mesh::TurnedBox> GroundBoxes() const override;
	virtual float LampPower(int32 Lamp) const override;
	virtual float LampNow(int32 Lamp) const override { return 1.f; }
	virtual FVector2D LampSize(int32 Lamp) const override;
	virtual USoundBase* StrikeSound() const override { return nullptr; }
	virtual void Noises(const yr::Camera2D& Cam) override;

private:
	/** The water round the player: how it moves is heard, and so is every step in it. */
	void Wade(const APawn* Pawn, yr::plan::P2 Here, float DeltaSeconds);

	const yr::pools::Level* Baths = nullptr; // in what the base holds
	std::vector<int> WindowOf;               // by lamp: the row of windows it stands for, -1 for none
	UPROPERTY() TObjectPtr<UAudioComponent> Lapping;
	yr::plan::P2 Was;
	double Strode = 0, NextNoise = 0;
	float Moving = 0.f; // how much the water moves here, 0 to 1
	int32 Step = 0;
	bool bWas = false, bNear = false, bUnder = false;
};
