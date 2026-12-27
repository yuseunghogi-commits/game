#include "YRAcoustics.h"

#include "Components/AudioComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/ReverbEffect.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "YRLightRig.h"
#include "YRMaterialLibrary.h"

namespace
{
	/** How a level sounds: how long a noise stays (s), how much of its high notes stay as long, how strongly the place answers, after how long (s); how loud one lamp buzzes; the step on its floor; whether anything is heard from afar. */
	struct FPlaceSound
	{
		float Decay, High, Gain, Late;
		float Lamp;
		const TCHAR* Step;
		bool bFar;
	};
	const TCHAR* const Carpet = TEXT("S_YRStepCarpet");
	const TCHAR* const Concrete = TEXT("S_YRStepConcrete");
	const TCHAR* const Tile = TEXT("S_YRStepTile");

	FPlaceSound SoundOf(int32 Level)
	{
		switch (Level)
		{
		case YRAcoustics::kDrift: return {3.6f, 0.50f, 0.30f, 0.050f, 0.f, nullptr, false}; // it has its own steps, and every lamp hangs in the air
		case 0: return {0.75f, 0.45f, 0.24f, 0.012f, 0.50f, Carpet, true}; // carpet and ceiling tiles swallow nearly all of it, but there is so much of it
		case 1: return {3.40f, 0.55f, 0.34f, 0.030f, 0.55f, Concrete, true};
		case 2: return {2.10f, 0.60f, 0.36f, 0.014f, 0.32f, Concrete, true};
		case 3: return {0.60f, 0.50f, 0.20f, 0.010f, 0.f, Carpet, true}; // bulbs do not hum
		case 4: return {2.00f, 0.75f, 0.32f, 0.020f, 0.30f, Tile, true};
		case 5: return {3.20f, 0.65f, 0.32f, 0.035f, 0.30f, Tile, true};
		case 6: return {0.90f, 0.40f, 0.08f, 0.060f, 0.35f, Concrete, false}; // out of doors only the house fronts answer
		case 7: return {4.40f, 0.80f, 0.40f, 0.035f, 0.f, Tile, false};
		case 8: return {3.20f, 0.60f, 0.34f, 0.020f, 0.f, nullptr, false}; // Levels 8 to 12 bring their own steps and lamps (YRStage.h)
		case 9: return {0.80f, 0.30f, 0.05f, 0.080f, 0.f, nullptr, false};
		case 10: return {1.20f, 0.60f, 0.24f, 0.012f, 0.f, nullptr, false};
		case 11: return {3.00f, 0.65f, 0.28f, 0.035f, 0.f, nullptr, false};
		case 12: return {1.40f, 0.60f, 0.26f, 0.016f, 0.f, nullptr, false};
		default: return {2.00f, 0.60f, 0.20f, 0.040f, 0.f, Concrete, true};
		}
	}

	constexpr int32 kVoices = 4;
	constexpr float kLampInner = 70.f, kLampFalloff = 850.f;
}

void YRAcoustics::Shape(USoundAttenuation& Range, float InnerCm, float FalloffCm, bool bThroughWalls)
{
	FSoundAttenuationSettings& A = Range.Attenuation;
	A.bAttenuate = true;
	A.bSpatialize = true;
	A.AttenuationShapeExtents = FVector(InnerCm, 0.f, 0.f);
	A.FalloffDistance = FalloffCm;
	// air and carpets take the high notes first
	A.bAttenuateWithLPF = true;
	A.LPFRadiusMin = InnerCm + 0.15f * FalloffCm;
	A.LPFRadiusMax = InnerCm + FalloffCm;
	A.LPFFrequencyAtMin = 20000.f;
	A.LPFFrequencyAtMax = 1400.f;
	// the further away, the more of what is heard is the room and not the thing
	A.bEnableReverbSend = true;
	A.ReverbSendMethod = EReverbSendMethod::Linear;
	A.ReverbWetLevelMin = 0.30f;
	A.ReverbWetLevelMax = 0.95f;
	A.ReverbDistanceMin = InnerCm;
	A.ReverbDistanceMax = InnerCm + 0.8f * FalloffCm;
	A.bEnableOcclusion = !bThroughWalls;
	A.OcclusionTraceChannel = ECC_Visibility;
	A.OcclusionLowPassFilterFrequency = 750.f;
	A.OcclusionVolumeAttenuation = 0.55f;
	A.OcclusionInterpolationTime = 0.25f;
}

void UYRAcoustics::Enter(int32 Level, UYRMaterialLibrary* InLibrary)
{
	Close();
	Number = Level;
	Library = InLibrary;
	const FPlaceSound S = SoundOf(Number);
	if (!LampRange)
	{
		LampRange = NewObject<USoundAttenuation>(this);
		YRAcoustics::Shape(*LampRange, kLampInner, kLampFalloff);
		LampRange->Attenuation.LPFFrequencyAtMax = 2600.f;
		StepRange = NewObject<USoundAttenuation>(this);
		YRAcoustics::Shape(*StepRange, 300.f, 1500.f, true); // the player's own: nothing stands between
		StepRange->Attenuation.LPFRadiusMin = 1500.f;
		FarRange = NewObject<USoundAttenuation>(this);
		YRAcoustics::Shape(*FarRange, 1200.f, 4000.f, true); // these come through many walls already
		FarRange->Attenuation.bAttenuateWithLPF = false;
	}
	Room = NewObject<UReverbEffect>(this);
	Room->DecayTime = S.Decay;
	Room->DecayHFRatio = S.High;
	Room->Gain = S.Gain;
	Room->GainHF = 0.35f + 0.6f * S.High;
	Room->LateDelay = S.Late;
	Room->LateGain = 1.26f;
	Room->Density = 1.f;
	Room->Diffusion = 0.9f;
	RoomTag = *FString::Printf(TEXT("YRPlace%d"), Number);
	UGameplayStatics::ActivateReverbEffect(this, Room, RoomTag, 1.f, 1.f, 1.5f);
	NextFar = FMath::FRandRange(35.f, 80.f);
}

void UYRAcoustics::Close()
{
	if (!RoomTag.IsNone()) UGameplayStatics::DeactivateReverbEffect(this, RoomTag);
	RoomTag = NAME_None;
	for (UAudioComponent* C : Buzzes) if (C) C->Stop();
	Buzzes.Reset();
	Voices.Reset();
	bWas = false;
	Strode = 0.f;
}

void UYRAcoustics::Tick(const APawn* Pawn, const FVector& Eye, const AYRLightRig* Rig, bool bWet, const TCHAR* Floor, float DeltaSeconds)
{
	if (!Library || !Pawn) return;
	Lamps(Eye, Rig, DeltaSeconds);
	Steps(Pawn, bWet, Floor);
	FarOff(Eye, DeltaSeconds);
}

void UYRAcoustics::Lamps(const FVector& Eye, const AYRLightRig* Rig, float DeltaSeconds)
{
	const float Loud = SoundOf(Number).Lamp;
	USoundBase* Buzz = Loud > 0.f ? Library->Find(TEXT("S_YRLampLoop")) : nullptr;
	if (!Buzz || !Rig) return;
	TArray<AYRLightRig::FBurning> Near;
	Rig->Nearest(Eye, kVoices, kLampInner + kLampFalloff, Near);
	Voices.SetNum(kVoices);
	if (Buzzes.Num() < kVoices) Buzzes.SetNum(kVoices);
	for (int32 K = 0; K < kVoices; ++K)
	{
		FVoice& V = Voices[K];
		const AYRLightRig::FBurning* Mine = Near.FindByPredicate([&V](const AYRLightRig::FBurning& B) { return B.Slot == V.Slot && FVector::DistSquared(B.Where, V.Where) < 100.0; });
		// a voice only goes to another lamp once it is silent
		if (!Mine && V.Volume < 0.01f)
		{
			Mine = Near.FindByPredicate([this](const AYRLightRig::FBurning& B) { return !Voices.ContainsByPredicate([&B](const FVoice& O) { return O.Slot == B.Slot && FVector::DistSquared(O.Where, B.Where) < 100.0; }); });
			V.Slot = Mine ? Mine->Slot : -1;
			if (Mine) V.Where = Mine->Where;
			if (Mine && Buzzes[K])
			{
				Buzzes[K]->SetWorldLocation(V.Where);
				Buzzes[K]->SetPitchMultiplier(0.985f + 0.03f * FMath::Frac(static_cast<float>(V.Where.X * 0.0137 + V.Where.Y * 0.0071))); // no two alike, and each always the same
			}
		}
		// it follows the lamp's flicker at once, and comes and goes softly otherwise
		const float To = Mine ? Loud * Mine->Share : 0.f;
		V.Volume += (To - V.Volume) * FMath::Min(1.f, DeltaSeconds * (Mine && V.Volume > 0.5f * Loud ? 40.f : 5.f));
		if (!Buzzes[K])
		{
			if (!Mine) continue;
			Buzzes[K] = UGameplayStatics::SpawnSoundAtLocation(this, Buzz, V.Where, FRotator::ZeroRotator, 1.f, 1.f, static_cast<float>(K) * 1.37f, LampRange, nullptr, false);
			if (!Buzzes[K]) continue;
		}
		Buzzes[K]->SetVolumeMultiplier(FMath::Max(0.001f, V.Volume)); // at nought it would stop
	}
}

void UYRAcoustics::Steps(const APawn* Pawn, bool bWet, const TCHAR* Floor)
{
	const TCHAR* Name = Floor ? Floor : SoundOf(Number).Step;
	const FVector Here = Pawn->GetActorLocation();
	const float Went = bWas ? static_cast<float>(FVector::Dist2D(Here, Was)) : 0.f;
	Was = Here;
	bWas = true;
	const ACharacter* Ch = Cast<ACharacter>(Pawn);
	const bool bFalls = Ch && Ch->GetCharacterMovement() && Ch->GetCharacterMovement()->IsFalling();
	if (!Name || bWet || bFalls || Went > 200.f) { Strode = 0.f; return; } // in water, in the air, or carried somewhere
	const float Speed = static_cast<float>(Pawn->GetVelocity().Size2D());
	const float Quick = FMath::Clamp((Speed - 80.f) / 320.f, 0.f, 1.f);
	if (Speed < 10.f) { Strode = FMath::Max(Strode, 40.f); return; } // the first step comes soon after setting out
	Strode += Went;
	if (Strode < FMath::Lerp(62.f, 118.f, Quick)) return;
	Strode = 0.f;
	const bool bStooped = Ch && Ch->bIsCrouched;
	if (USoundBase* Step = Library->Find(Name))
		UGameplayStatics::PlaySoundAtLocation(this, Step, Here - FVector(0, 0, bStooped ? 40 : 80), (bStooped ? 0.12f : FMath::Lerp(0.26f, 0.48f, Quick)) * FMath::FRandRange(0.85f, 1.1f), FMath::FRandRange(0.94f, 1.06f), 0.f, StepRange);
}

void UYRAcoustics::FarOff(const FVector& Eye, float DeltaSeconds)
{
	if (!SoundOf(Number).bFar) return;
	NextFar -= DeltaSeconds;
	if (NextFar > 0.f) return;
	NextFar = FMath::FRandRange(55.f, 170.f);
	const float Angle = FMath::FRandRange(0.f, 2.f * UE_PI), Away = FMath::FRandRange(1400.f, 2800.f);
	if (USoundBase* What = Library->Find(TEXT("S_YRFar")))
		UGameplayStatics::PlaySoundAtLocation(this, What, Eye + FVector(Away * FMath::Cos(Angle), Away * FMath::Sin(Angle), 0.f), FMath::FRandRange(0.35f, 0.75f), FMath::FRandRange(0.88f, 1.05f), 0.f, FarRange);
}
