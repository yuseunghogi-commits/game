#include "YRSuburbLevel.h"

#include "YRAcoustics.h"
#include "Components/AudioComponent.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "YRConvert.h"
#include "YRMaterialLibrary.h"
#include "YRSaveGame.h"
#include "YRSettings.h"
#include "Mesh/YRSuburbMesh.h"

DEFINE_LOG_CATEGORY_STATIC(LogYREstate, Log, All);

namespace
{
	constexpr double kFlagSeconds = 0.28, kLeafSeconds = 1.6, kFlagsWithinM = 45.0, kFlagsStepM = 5.0;
	yr::suburb::V3 Core(const FVector& V, double Scale) { return {V.X / Scale, V.Z / Scale, V.Y / Scale}; }
	double Eased(double T) { return T * T * (3.0 - 2.0 * T); }
}

void UYRSuburbLevel::Take(const FYRMapPtr& InMap)
{
	Super::Take(InMap);
	Estate = &In(InMap);
	Map = &Estate->map;
	State = yr::suburb::State();
	State.up.assign(Estate->boxes.size(), 0);
	const FYRPlanLighting& L = UYRSettings::Get().EstateLight;
	Style.Lumens = L.Lumens;
	Style.RadiusCm = L.RadiusCm;
	Style.BounceFraction = L.BounceFraction;
	Style.MinUnshadowedCm = L.MinUnshadowedRadiusCm;
	Style.AmbientLux = L.AmbientLux;
	Style.RealGain = L.RealGain;
	Style.RealFill = L.RealFill;
	Style.RealStops = L.RealStops;
	Style.SightM = 56.0;
	Style.bOpenAir = true;
	Style.MistPerM = 0.034f;
	Style.MistHalfM = 10.f;
	Style.Mist = FLinearColor(5.6f, 7.4f, 7.6f);
	Style.HumVolume = 0.05f;
	Style.WhiteTemp = 6500.f;
	Style.DropM = 0.06;
	Style.Cold = FLinearColor(0.80f, 1.f, 0.80f);  // an old mercury lamp
	Style.Warm = FLinearColor(1.f, 0.62f, 0.26f);  // sodium
	Style.Floor = FLinearColor(1.f, 0.96f, 0.88f);
	Style.Ambient = FLinearColor(0.62f, 0.80f, 1.f);
}

bool UYRSuburbLevel::Restore(const UYRSaveGame& From)
{
	State = yr::suburb::State();
	State.up.assign(Estate->boxes.size(), 0);
	if (From.MapPrint != static_cast<int64>(yr::suburb::Print(*Estate))) return false;
	// the latch, then the letter boxes whose flags are up
	if (From.Changed.Num() > 0) State.unlatched = From.Changed[0] != 0;
	for (int32 K = 1; K < From.Changed.Num(); ++K)
		if (From.Changed[K] >= 0 && From.Changed[K] < static_cast<int32>(State.up.size())) State.up[static_cast<size_t>(From.Changed[K])] = 1;
	return true;
}

void UYRSuburbLevel::Save(UYRSaveGame& Into) const
{
	Into.MapPrint = static_cast<int64>(yr::suburb::Print(*Estate));
	Into.Changed.Reset();
	Into.Changed.Add(State.unlatched ? 1 : 0);
	for (size_t K = 0; K < State.up.size(); ++K) if (State.up[K]) Into.Changed.Add(static_cast<int32>(K));
}

void UYRSuburbLevel::Open(AYRLightRig* InRig, UYRMaterialLibrary* InLibrary, UAudioComponent* InHum, USoundAttenuation* InRange)
{
	Super::Open(InRig, InLibrary, InHum, InRange);
	Up.assign(State.up.begin(), State.up.end());
	bFlags = false;
	DoorsOpen = State.unlatched ? 1.0 : 0.0;
	for (int32 K = 0; K < 2; ++K)
	{
		FActorSpawnParameters P;
		P.Name = MakeUniqueObjectName(GetWorld()->PersistentLevel, AYRPlanDoor::StaticClass(), TEXT("YRFrontDoor"));
		Doors[K] = GetWorld()->SpawnActor<AYRPlanDoor>(AYRPlanDoor::StaticClass(), FTransform::Identity, P);
		if (!Doors[K]) continue;
		Doors[K]->Build(yr::mesh::BuildSuburbDoor(*Estate, K == 1), Library);
		Doors[K]->Swing(DoorsOpen);
	}
	if (!Far)
	{
		Far = NewObject<USoundAttenuation>(this);
		YRAcoustics::Shape(*Far, 400.f, 4200.f);
	}
	UAudioComponent* Outside = nullptr;
	if (USoundBase* Loop = Library->Find(TEXT("S_YRNightLoop"))) Outside = UGameplayStatics::CreateSound2D(this, Loop, 1.f, 1.f, 0.f, nullptr, true, false);
	if (Outside) Outside->Play();
	Voices.Add(Outside);
	Night = 1.f;
	// both at the same moment: from between the two it cannot be told which it comes from
	if (USoundBase* Tune = Library->Find(TEXT("S_YRMusicBox")))
		for (const int32 House : {Estate->out, Estate->in})
		{
			const yr::plan::P2 At = Estate->houses[static_cast<size_t>(House)].at;
			Voices.Add(UGameplayStatics::SpawnSoundAtLocation(this, Tune, YRConv::ToUE(At.x, At.z, 1.3), FRotator::ZeroRotator, 0.45f, 1.f, 0.f, Far, nullptr, false));
		}
	NextNoise = Time + 25.0;
	UE_LOG(LogYREstate, Log, TEXT("The two that are one: doors at (%.0f, %.0f) and (%.0f, %.0f), %.0f m of walking away; %d houses, %d letter boxes"),
		Estate->door.x * YRConv::M, Estate->door.z * YRConv::M, Estate->latch.x * YRConv::M, Estate->latch.z * YRConv::M, Estate->walk,
		static_cast<int32>(Estate->houses.size()), static_cast<int32>(Estate->boxes.size()));
}

void UYRSuburbLevel::Close()
{
	for (UAudioComponent* Plays : Voices) if (Plays) { Plays->Stop(); Plays->DestroyComponent(); }
	Voices.Reset();
	for (TObjectPtr<AYRPlanDoor>& Door : Doors) { if (Door) Door->Destroy(); Door = nullptr; }
	Super::Close();
}

void UYRSuburbLevel::Play(const TCHAR* Name, const yr::suburb::V3& At, float Volume, float Pitch) const
{
	if (USoundBase* Sound = Library->Find(Name)) UGameplayStatics::PlaySoundAtLocation(this, Sound, YRConv::ToUE(At.x, At.z, At.y), Volume, Pitch, 0.f, Range);
}

yr::suburb::V3 UYRSuburbLevel::DoorOf(int32 House) const
{
	const yr::suburb::House& H = Estate->houses[static_cast<size_t>(House)];
	const yr::plan::P2 At = yr::suburb::At(H, H.doorU, -H.d / 2);
	return {At.x, 1.1, At.z};
}

void UYRSuburbLevel::Tick(APawn* Pawn, const yr::Camera2D& Cam, float DeltaSeconds)
{
	Super::Tick(Pawn, Cam, DeltaSeconds);
	Tried = FMath::Max(0.0, Tried - DeltaSeconds);
	if (KnockAt >= 0 && (KnockIn -= DeltaSeconds) <= 0.0)
	{
		Play(TEXT("S_YRDoorKnock"), DoorOf(KnockAt), 1.f);
		KnockAt = -1;
	}
	PoseFlags(Cam, DeltaSeconds);
	PoseDoors(DeltaSeconds);
	Listen(Cam, DeltaSeconds);
}

void UYRSuburbLevel::PoseFlags(const yr::Camera2D& Cam, float DeltaSeconds)
{
	const yr::plan::P2 Here{Cam.x, Cam.z};
	if (!bFlags || yr::plan::Length(Here - FlagsAt) > kFlagsStepM)
	{
		FlagsAt = Here;
		Boxes.clear();
		for (size_t K = 0; K < Estate->boxes.size(); ++K)
			if (yr::plan::Length(Estate->boxes[K].at - Here) < kFlagsWithinM) Boxes.push_back(static_cast<int>(K));
		bFlags = false;
	}
	for (size_t K = 0; K < Up.size(); ++K)
	{
		const double To = State.up[K] ? 1.0 : 0.0;
		if (Up[K] == To) continue;
		Up[K] = To > Up[K] ? FMath::Min(To, Up[K] + DeltaSeconds / kFlagSeconds) : FMath::Max(To, Up[K] - DeltaSeconds / kFlagSeconds);
		bFlags = false;
	}
	if (bFlags || !Doors[0]) return;
	bFlags = true;
	std::vector<double> How;
	for (int Box : Boxes) How.push_back(Eased(Up[static_cast<size_t>(Box)]));
	Doors[0]->Fit(0, yr::mesh::BuildSuburbFlags(*Estate, Boxes, How));
}

void UYRSuburbLevel::PoseDoors(float DeltaSeconds)
{
	if (!State.unlatched || DoorsOpen >= 1.0) return;
	DoorsOpen = FMath::Min(1.0, DoorsOpen + DeltaSeconds / kLeafSeconds);
	for (AYRPlanDoor* Door : Doors) if (Door) Door->Swing(Eased(DoorsOpen));
}

void UYRSuburbLevel::Listen(const yr::Camera2D& Cam, float DeltaSeconds)
{
	const int32 Shape = Map->FloorAt(yr::plan::P2{Cam.x, Cam.z});
	const bool bInside = Shape >= 0 && !yr::suburb::Outdoors(Map->shapes[static_cast<size_t>(Shape)].kind);
	Night += ((bInside ? 0.16f : 0.8f) - Night) * FMath::Min(1.f, DeltaSeconds * 3.f);
	if (Voices.Num() > 0 && Voices[0]) Voices[0]->SetVolumeMultiplier(Night);
}

void UYRSuburbLevel::Noises(const yr::Camera2D& Cam)
{
	if (Time < NextNoise) return;
	NextNoise = Time + FMath::FRandRange(35.0, 80.0);
	// somewhere out there a door goes, though nobody lives here
	Somewhere(Cam, 16.0, 23.0, 1.2, Library->Find(FMath::FRandRange(0.f, 1.f) < 0.6f ? TEXT("S_YRHouseDoor") : TEXT("S_YRBoxFlag")), 0.6f);
}

FVector UYRSuburbLevel::StartLocation() const { return YRConv::ToUE(Estate->start.x, Estate->start.z, 0.0) + FVector(0, 0, 100); }
FRotator UYRSuburbLevel::StartRotation() const { return FRotator(0.f, static_cast<float>(YRConv::YawToUE(Estate->start.yaw)), 0.f); }

FYRChunkJob UYRSuburbLevel::ChunkWork(int32 Chunk) const { return [Made = Held, Chunk]() { return yr::mesh::BuildSuburbChunk(In(Made), Chunk); }; }

const TCHAR* UYRSuburbLevel::StepAt(yr::plan::P2 At) const
{
	const int32 Shape = Map->FloorAt(At);
	switch (Shape < 0 ? -1 : Map->shapes[static_cast<size_t>(Shape)].kind)
	{
	case yr::suburb::Hall: case yr::suburb::Store: return TEXT("S_YRPlankStep");
	case yr::suburb::Living: case yr::suburb::Bedroom: case yr::suburb::Odd: case yr::suburb::Lawn: return TEXT("S_YRStepCarpet");
	case yr::suburb::Kitchen: case yr::suburb::Bath: return TEXT("S_YRStepTile");
	default: return nullptr;
	}
}

float UYRSuburbLevel::LampPower(int32 Lamp) const { return static_cast<float>(Map->lamps[static_cast<size_t>(Lamp)].power); }

bool UYRSuburbLevel::GoesOver(int32 Lamp) const { return Map->lamps[static_cast<size_t>(Lamp)].zone == 1; } // a street lamp

FVector2D UYRSuburbLevel::LampSize(int32 Lamp) const
{
	const yr::plan::Lamp& L = Map->lamps[static_cast<size_t>(Lamp)];
	if (L.zone == 1) return FVector2D(20.0, 40.0);
	if (L.zone == 2) return FVector2D(14.0, 14.0);
	return L.warm ? FVector2D(32.0, 32.0) : FVector2D(110.0, 6.0);
}

FLinearColor UYRSuburbLevel::LampColour(int32 Lamp) const
{
	const yr::plan::Lamp& L = Map->lamps[static_cast<size_t>(Lamp)];
	if (L.zone >= 2 && L.warm) return FLinearColor(1.f, 0.80f, 0.52f); // a bulb
	return Super::LampColour(Lamp);
}

FString UYRSuburbLevel::AimHint(const FVector& Eye, const FVector& Look) const
{
	const yr::suburb::V3 From = Core(Eye, YRConv::M), Way = Core(Look, 1.0);
	const int32 Box = yr::suburb::AimedAt(*Estate, From, Way);
	if (Box >= 0) return State.up[static_cast<size_t>(Box)] ? TEXT("Left click / E: lower the flag") : TEXT("Left click / E: raise the flag");
	if (State.unlatched) return FString();
	if (yr::suburb::LatchAimedAt(*Estate, From, Way)) return TEXT("Left click / E: turn the latch");
	return yr::suburb::DoorAimedAt(*Estate, From, Way) >= 0 ? FString(TEXT("Left click / E: try the door")) : FString();
}

void UYRSuburbLevel::Use(const FVector& Eye, const FVector& Look)
{
	const yr::suburb::V3 From = Core(Eye, YRConv::M), Way = Core(Look, 1.0);
	const int32 Box = yr::suburb::AimedAt(*Estate, From, Way);
	if (Box >= 0)
	{
		const std::vector<uint8_t> Was = State.up;
		yr::suburb::Turn(*Estate, State, Box);
		for (size_t K = 0; K < Was.size(); ++K) // the other half's can be heard too
			if (Was[K] != State.up[K]) Play(TEXT("S_YRBoxFlag"), yr::suburb::PlaceOf(*Estate, static_cast<int>(K)), 0.9f, State.up[K] ? 1.05f : 0.94f);
		return;
	}
	if (State.unlatched) return;
	if (yr::suburb::LatchAimedAt(*Estate, From, Way))
	{
		State.unlatched = true;
		for (const int32 House : {Estate->in, Estate->out})
		{
			Play(TEXT("S_YRHouseLatch"), DoorOf(House), 1.f);
			Play(TEXT("S_YRHouseDoor"), DoorOf(House), 1.f);
		}
		return;
	}
	const int32 House = yr::suburb::DoorAimedAt(*Estate, From, Way);
	if (House < 0 || Tried > 0.0) return;
	Tried = 0.9;
	Play(TEXT("S_YRDoorRattle"), DoorOf(House), 0.9f, FMath::FRandRange(0.95f, 1.05f));
	if (House != Estate->in && House != Estate->out) return;
	KnockAt = House == Estate->in ? Estate->out : Estate->in; // whoever tries the one, tries the other
	KnockIn = 0.12;
}

bool UYRSuburbLevel::IsPastWayOut(const FVector& Where) const
{
	double X, Z;
	YRConv::FromUE(Where, X, Z);
	return DoorsOpen > 0.6 && yr::suburb::PastDoor(*Estate, X, Z);
}

FString UYRSuburbLevel::DebugText() const
{
	int32 Raised = 0;
	for (uint8_t Is : State.up) Raised += Is;
	return FString::Printf(TEXT("level6 seed %u | the way on (%.0f, %.0f), its latch (%.0f, %.0f) %s | %d flags up of %d, %d shown\n"), Estate->seed,
		Estate->door.x * YRConv::M, Estate->door.z * YRConv::M, Estate->latch.x * YRConv::M, Estate->latch.z * YRConv::M, State.unlatched ? TEXT("turned") : TEXT("shut"),
		Raised, static_cast<int32>(State.up.size()), static_cast<int32>(Boxes.size())) + Super::DebugText();
}
