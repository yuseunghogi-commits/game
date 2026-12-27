// How the places sound: how each of them answers (reverberation), what a wall and a distance do to a sound,
// the buzz of the nearest lamps, the player's own steps and, now and then, something far away that is never
// explained. The even beds of sound (the hum of all lamps, the air) are the world subsystem's and the levels'.
#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "YRAcoustics.generated.h"

class APawn;
class AYRLightRig;
class UAudioComponent;
class UReverbEffect;
class USoundAttenuation;
class UYRMaterialLibrary;

namespace YRAcoustics
{
	/**
	 * Heard in full within InnerCm and not at all FalloffCm further; duller the further away it is, and duller and quieter
	 * from behind a wall (bThroughWalls: only duller with distance, for what is meant to be heard from anywhere).
	 */
	YELLOWROOMS_API void Shape(USoundAttenuation& Range, float InnerCm, float FalloffCm, bool bThroughWalls = false);
	/** The number of Level 0.5 here, where the others have their own. */
	constexpr int32 kDrift = -1;
}

UCLASS()
class YELLOWROOMS_API UYRAcoustics : public UObject
{
	GENERATED_BODY()
public:
	/** The player is in this level now (0 to 13, or kDrift). */
	void Enter(int32 Level, UYRMaterialLibrary* InLibrary);
	/** Every frame. bWet: the player stands in water, whose steps are the level's own. Floor: the step on the floor there, null for the level's usual one. */
	void Tick(const APawn* Pawn, const FVector& Eye, const AYRLightRig* Rig, bool bWet, const TCHAR* Floor, float DeltaSeconds);
	/** Everything of it falls silent. */
	void Close();

private:
	void Lamps(const FVector& Eye, const AYRLightRig* Rig, float DeltaSeconds);
	void Steps(const APawn* Pawn, bool bWet, const TCHAR* Floor);
	void FarOff(const FVector& Eye, float DeltaSeconds);

	/** One buzz, and the lamp it hangs under. */
	struct FVoice { int32 Slot = -1; FVector Where = FVector::ZeroVector; float Volume = 0.f; };
	UPROPERTY() TObjectPtr<UYRMaterialLibrary> Library;
	UPROPERTY() TObjectPtr<UReverbEffect> Room;
	UPROPERTY() TArray<TObjectPtr<UAudioComponent>> Buzzes;
	UPROPERTY() TObjectPtr<USoundAttenuation> LampRange;
	UPROPERTY() TObjectPtr<USoundAttenuation> StepRange;
	UPROPERTY() TObjectPtr<USoundAttenuation> FarRange;
	TArray<FVoice> Voices;
	FName RoomTag;
	int32 Number = 0;
	FVector Was = FVector::ZeroVector;
	bool bWas = false;
	float Strode = 0.f, NextFar = 60.f;
};
