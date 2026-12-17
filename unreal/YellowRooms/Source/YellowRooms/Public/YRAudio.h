// Procedural sound: the fluorescent hum (mains frequency and harmonics with a slow, uneven
// wobble), and short one-shot cues generated on demand (a ballast tick, a distant knock, a buzz).
// No recorded audio is used.
#pragma once

#include "CoreMinimal.h"
#include "Sound/SoundWaveProcedural.h"
#include <atomic>
#include "YRAudio.generated.h"

UCLASS()
class YELLOWROOMS_API UYRHumWave : public USoundWaveProcedural
{
	GENERATED_BODY()
public:
	UYRHumWave(const FObjectInitializer& ObjectInitializer);
	virtual int32 OnGeneratePCMAudio(TArray<uint8>& OutAudio, int32 NumSamples) override;
	/** 0..1: how many lit troffers are near (set from the game thread; read on the audio thread). */
	std::atomic<float> Density{0.6f};
private:
	double Phase = 0;
	double Wobble = 0;
	uint32 Noise = 12345;
};

namespace YRAudio
{
	enum class ECue : uint8 { Tick, Knock, Buzz };
	/** A one-shot procedural wave holding the cue's samples. */
	USoundWaveProcedural* MakeCue(UObject* Outer, ECue Cue, uint32 Seed);
}
