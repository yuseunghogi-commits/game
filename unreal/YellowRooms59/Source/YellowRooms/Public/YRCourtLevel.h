// Level 13, Bryony Court (Core/YRCourt.h), in the game: yards of windows. A few stand open on places the player has come
// through; one can climb into those. All but one of them lead out at the window across the same yard.
#pragma once

#include "CoreMinimal.h"
#include "YRPlanLevel.h"
#include "Core/YRCourt.h"
#include "YRCourtLevel.generated.h"

UCLASS()
class YELLOWROOMS_API UYRCourtLevel : public UYRPlanLevel
{
	GENERATED_BODY()
public:
	static FYRMapPtr LayOut(uint32 Seed) { return YRLayOut<yr::court::Level>(Seed, &yr::court::Build); }
	static const yr::court::Level& In(const FYRMapPtr& Made) { return static_cast<const TYRMap<yr::court::Level>&>(*Made).Level; }

	virtual void Take(const FYRMapPtr& InMap) override;
	virtual bool Restore(const UYRSaveGame& From) override;
	virtual void Open(AYRLightRig* InRig, UYRMaterialLibrary* InLibrary, UAudioComponent* InHum, USoundAttenuation* InRange) override;
	virtual void Close() override;
	virtual void Tick(APawn* Pawn, const yr::Camera2D& Cam, float DeltaSeconds) override;
	virtual FVector StartLocation() const override;
	virtual FRotator StartRotation() const override;
	virtual FString AimHint(const FVector& Eye, const FVector& Look) const override;
	virtual void Use(const FVector& Eye, const FVector& Look) override;
	virtual bool TakesElsewhere(yr::plan::Pose& To) override;
	virtual bool IsWayOutOpen() const override { return bOut; }
	virtual bool IsPastWayOut(const FVector& Where) const override { return bOut; }
	virtual void Save(UYRSaveGame& Into) const override;
	virtual FString DebugText() const override;
	virtual yr::mesh::ChunkBuild BuildChunk(int32 Chunk) const override;

	/** What a save keeps of the windows, and back again; false when it does not fit this map. */
	static TArray<int32> Pack(const yr::court::State& Now);
	static bool Unpack(const yr::court::Level& Level, const TArray<int32>& From, yr::court::State& Out);

protected:
	virtual float LampPower(int32 Lamp) const override;
	virtual float LampNow(int32 Lamp) const override { return 1.f; }
	virtual FVector2D LampSize(int32 Lamp) const override;
	virtual USoundBase* StrikeSound() const override { return nullptr; }
	virtual void Noises(const yr::Camera2D& Cam) override;

private:
	/** What the windows of the yards about show, a mesh for each yard: made when the yard comes near and again when its windows change. */
	void PoseWindows(const yr::Camera2D& Cam);
	/** Close to an open window the place behind it can be heard. */
	void Listen(const yr::Camera2D& Cam, float DeltaSeconds);
	bool IsUpAt(int32 Yard) const;
	void Fade(float From, float To, float Seconds, bool bHold) const;

	const yr::court::Level* Court = nullptr; // in what the base holds
	yr::court::State State;
	std::vector<int> StageOf;                // by lamp: the window it stands behind, -1 for none
	std::vector<std::vector<int>> ChunksOf;  // by yard: the chunks its open windows lie in
	UPROPERTY() TMap<int32, TObjectPtr<AYRPlanDoor>> Windows; // by yard; it has no leaf, only what is seen
	TSet<int32> Stale;                       // yards whose windows have changed since
	UPROPERTY() TObjectPtr<UAudioComponent> Voice;
	int32 VoiceOf = -1;                      // the scene it belongs to
	float Loud = 0.f;
	int32 Climbing = -1;                         // the window being climbed into
	double Climbed = 0, NextNoise = 0;       // s since; when
	bool bOut = false;
};
