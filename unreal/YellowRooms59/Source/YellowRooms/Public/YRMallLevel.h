// Level 5, Tansy Cross (Core/YRMall.h), in the game: once round the way about its middle and the whole place is an age
// older, or younger. For a moment every light is out, and what is loaded is built again.
#pragma once

#include "CoreMinimal.h"
#include "YRPlanLevel.h"
#include "Core/YRMall.h"
#include "YRMallLevel.generated.h"

UCLASS()
class YELLOWROOMS_API UYRMallLevel : public UYRPlanLevel
{
	GENERATED_BODY()
public:
	static FYRMapPtr LayOut(uint32 Seed) { return YRLayOut<yr::mall::Level>(Seed, &yr::mall::Build); }
	static const yr::mall::Level& In(const FYRMapPtr& Made) { return static_cast<const TYRMap<yr::mall::Level>&>(*Made).Level; }

	virtual void Take(const FYRMapPtr& InMap) override;
	virtual bool Restore(const UYRSaveGame& From) override;
	virtual void Open(AYRLightRig* InRig, UYRMaterialLibrary* InLibrary, UAudioComponent* InHum, USoundAttenuation* InRange) override;
	virtual void Close() override;
	virtual void Tick(APawn* Pawn, const yr::Camera2D& Cam, float DeltaSeconds) override;
	virtual FVector StartLocation() const override;
	virtual FRotator StartRotation() const override;
	virtual FString AimHint(const FVector& Eye, const FVector& Look) const override;
	virtual void Use(const FVector& Eye, const FVector& Look) override;
	virtual bool IsWayOutOpen() const override { return State.Open(); }
	virtual bool IsPastWayOut(const FVector& Where) const override;
	virtual void Save(UYRSaveGame& Into) const override;
	virtual FString DebugText() const override;
	virtual yr::mesh::ChunkBuild BuildChunk(int32 Chunk) const override;

protected:
	virtual float LampPower(int32 Lamp) const override;
	virtual float LampNow(int32 Lamp) const override;
	virtual FVector2D LampSize(int32 Lamp) const override;
	virtual FLinearColor LampColour(int32 Lamp) const override;

private:
	/** A round is complete: every light goes out, and what is about grows older or younger. */
	void Turn(int32 Way, const yr::Camera2D& Cam);
	void TickTurn(float DeltaSeconds);
	/** Put up what bars a way in this age and take down what does not; nothing comes up on someone who stands in it. */
	void PoseBars(const yr::Camera2D& Cam);
	void PoseHandles(float DeltaSeconds);
	void PoseGate(float DeltaSeconds, const yr::Camera2D& Cam);
	/** The music, the air and the ruin, each as loud as its age and the player's place have it. */
	void Listen(const yr::Camera2D& Cam, float DeltaSeconds);
	void Play(const TCHAR* Name, double X, double Z, double Y, float Volume, float Pitch = 1.f) const;

	const yr::mall::Level* Mall = nullptr; // in what the base holds
	yr::mall::State State;
	yr::mall::Round Round;
	/** The gate's two leaves; the first one's fixtures are the bolts and handle 0, the second one's is handle 1. */
	UPROPERTY() TObjectPtr<AYRPlanDoor> Leaves[2];
	/** The grille, the roller, the boards, as yr::mall::Bar numbers them. */
	UPROPERTY() TObjectPtr<AYRPlanDoor> Bars[3];
	UPROPERTY() TArray<TObjectPtr<UAudioComponent>> Voices;
	bool bUp[3] = {false, false, false};
	/** Chunks that still show another age: one a frame is built again, the nearest last in here. */
	TArray<int32> Stale;
	double Dark = 0;       // s for which the lights still stay out, at least
	bool bShallow = false; // there is no older or younger age: the light only sinks
	float Dip = 1.f;       // what is left of all light
	double Pull[2] = {0, 0}, Shake[2] = {0, 0}, Bolt[2] = {0, 0}, BoltIn[2] = {-1, -1}; // each handle's turn, its trembling, its bolt and when that moves
	double GateOpen = 0;
	float Heard[3] = {0, 0, 0};
};
