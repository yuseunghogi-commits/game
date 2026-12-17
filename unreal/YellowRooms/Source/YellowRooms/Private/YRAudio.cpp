#include "YRAudio.h"

namespace
{
	constexpr int32 kRate = 44100;
	inline float Rand(uint32& S) { S = S * 1664525u + 1013904223u; return ((S >> 9) & 0x7FFFFF) / float(0x7FFFFF) * 2.f - 1.f; }
}

UYRHumWave::UYRHumWave(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	SetSampleRate(kRate);
	NumChannels = 1;
	Duration = INDEFINITELY_LOOPING_DURATION;
	SoundGroup = SOUNDGROUP_Default;
	bLooping = true;
	// bProcedural is already set by USoundWaveProcedural's constructor
}

int32 UYRHumWave::OnGeneratePCMAudio(TArray<uint8>& OutAudio, int32 NumSamples)
{
	OutAudio.SetNumUninitialized(NumSamples * sizeof(int16));
	int16* Out = reinterpret_cast<int16*>(OutAudio.GetData());
	const float D = Density.load();
	for (int32 K = 0; K < NumSamples; ++K)
	{
		Phase += 2 * PI * 60.0 / kRate;
		Wobble += 2 * PI * 0.13 / kRate;
		const double W = 1.0 + 0.08 * FMath::Sin(Wobble) + 0.04 * FMath::Sin(Wobble * 2.7 + 1.3);
		// 120 Hz magnetostriction hum with odd harmonics, a thin band of noise from the tubes
		double S = 0.55 * FMath::Sin(2 * Phase) + 0.22 * FMath::Sin(4 * Phase + 0.4) + 0.12 * FMath::Sin(6 * Phase + 1.1) + 0.05 * FMath::Sin(10 * Phase);
		S = S * W + 0.025 * Rand(Noise);
		Out[K] = static_cast<int16>(FMath::Clamp(S * D * 0.18, -1.0, 1.0) * 32767);
	}
	if (Phase > 2 * PI * 1e4) Phase = FMath::Fmod(Phase, 2 * PI);
	return NumSamples * sizeof(int16);
}

USoundWaveProcedural* YRAudio::MakeCue(UObject* Outer, ECue Cue, uint32 Seed)
{
	USoundWaveProcedural* W = NewObject<USoundWaveProcedural>(Outer);
	W->SetSampleRate(kRate);
	W->NumChannels = 1;
	W->SoundGroup = SOUNDGROUP_Default;
	W->bLooping = false;
	const float Len = Cue == ECue::Tick ? 0.06f : Cue == ECue::Knock ? 0.5f : 1.2f;
	W->Duration = Len;
	const int32 N = static_cast<int32>(Len * kRate);
	TArray<int16> Pcm;
	Pcm.SetNumUninitialized(N);
	uint32 S = Seed | 1;
	double Lp = 0;
	for (int32 K = 0; K < N; ++K)
	{
		const double T = double(K) / kRate;
		double V = 0;
		switch (Cue)
		{
		case ECue::Tick: V = Rand(S) * FMath::Exp(-T * 90); break;
		case ECue::Knock: Lp += (Rand(S) - Lp) * 0.02; V = (Lp * 6 + 0.6 * FMath::Sin(2 * PI * 70 * T)) * FMath::Exp(-T * 9); break;
		case ECue::Buzz: V = 0.5 * FMath::Sign(FMath::Sin(2 * PI * 120 * T)) * FMath::Sin(PI * T / Len) * (0.7 + 0.3 * FMath::Sin(2 * PI * 7 * T)); V *= 0.4; break;
		}
		Pcm[K] = static_cast<int16>(FMath::Clamp(V, -1.0, 1.0) * 24000);
	}
	W->QueueAudio(reinterpret_cast<const uint8*>(Pcm.GetData()), Pcm.Num() * sizeof(int16));
	return W;
}
