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
	virtual bool IsWayOutOpen() const override { return State.Open(); }
	virtual bool IsPastWayOut(const FVector& Where) const override;
	virtual void Save(UYRSaveGame& Into) const override;
	virtual FString DebugText() const override;
	virtual FYRChunkJob ChunkWork(int32 Chunk) const override;

protected:
	virtual float LampPower(int32 Lamp) const override;
	virtual float LampNow(int32 Lamp) const override;
	virtual FVector2D LampSize(int32 Lamp) const override;
	virtual bool GivesWay(int32 Lamp) const override;
	virtual FLinearColor LampColour(int32 Lamp) const override;
	virtual int32 ShowsNow(float DeltaSeconds) const override;

private:
	/** A round is complete: every light goes out, and what is about grows older or younger. */
	void Turn(int32 Way, const yr::Camera2D& Cam);
	void TickTurn(float DeltaSeconds);
	/** Put the grille up in this age, or take it down; it does not come up on someone who stands in it. */
	void PoseGrille(const yr::Camera2D& Cam);
	void PoseGate(float DeltaSeconds, const yr::Camera2D& Cam);
	/** The music, the air and the ruin, each as loud as its age and the player's place have it. */
	void Listen(const yr::Camera2D& Cam, float DeltaSeconds);
	void Play(const TCHAR* Name, double X, double Z, double Y, float Volume, float Pitch = 1.f) const;

	const yr::mall::Level* Mall = nullptr; // in what the base holds
	yr::mall::State State;
	yr::mall::Round Round;
	/** The gate's two leaves; the first one's fixture is its bolts. */
	UPROPERTY() TObjectPtr<AYRPlanDoor> Leaves[2];
	UPROPERTY() TObjectPtr<AYRPlanDoor> Grille;
	UPROPERTY() TArray<TObjectPtr<UAudioComponent>> Voices;
	bool bGrilleUp = false;
	double Dark = 0;       // s for which the lights still stay out, at least
	bool bShallow = false; // there is no older or younger age: the light only sinks
	float Dip = 1.f;       // what is left of all light
	double Bolts = 0;      // drawn up, 0 to 1: they go first, then the leaves
	double GateOpen = 0;
	float Heard[3] = {0, 0, 0};
};
