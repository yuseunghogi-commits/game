#include "YRSchoolLevel.h"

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
#include "Mesh/YRSchoolMesh.h"

DEFINE_LOG_CATEGORY_STATIC(LogYRSchool, Log, All);

namespace
{
	constexpr double kLeafSeconds = 2.6, kStrokeSeconds = 1.5;
	yr::school::V3 Core(const FVector& V, double Scale) { return {V.X / Scale, V.Z / Scale, V.Y / Scale}; }
	double Eased(double T) { return T * T * (3.0 - 2.0 * T); }
	FLinearColor Colour(double Much, double R, double G, double B) { return FLinearColor(static_cast<float>(Much * R), static_cast<float>(Much * G), static_cast<float>(Much * B)); }
}

void UYRSchoolLevel::Take(const FYRMapPtr& InMap)
{
	Super::Take(InMap);
	School = &In(InMap);
	Map = &School->map;
	Works = yr::school::Clockwork();
	const FYRPlanLighting& L = UYRSettings::Get().SchoolLight;
	Style.Lumens = L.Lumens;
	Style.RadiusCm = L.RadiusCm;
	Style.BounceFraction = L.BounceFraction;
	Style.MinUnshadowedCm = L.MinUnshadowedRadiusCm;
	Style.AmbientLux = L.AmbientLux;
	Style.RealGain = L.RealGain;
	Style.RealFill = L.RealFill;
	Style.RealStops = L.RealStops;
	Style.SightM = 40.0;
	Style.HumVolume = 0.f;
	Style.RoomVolume = 0.6f;
	Style.WhiteTemp = 6200.f;
	Style.DropM = 0.12;
	Style.SourceCm = FVector2D(28.0, 28.0);
	Style.Warm = FLinearColor(1.f, 0.86f, 0.64f);
	Style.Floor = FLinearColor(1.f, 0.92f, 0.80f);
	Style.Ambient = FLinearColor(1.f, 0.90f, 0.78f);
}

bool UYRSchoolLevel::Restore(const UYRSaveGame& From)
{
	Works = yr::school::Clockwork();
	if (From.MapPrint != static_cast<int64>(yr::school::Print(*School))) return false;
	if (From.Changed.Num() != 1 || From.Changed[0] < 0 || From.Changed[0] >= yr::school::kDay || From.Changed[0] % yr::school::kStep) return true;
	Works.minutes = From.Changed[0];
	Works.shown = Works.minutes;
	Works.open = Works.minutes == School->week.Right();
	return true;
}

void UYRSchoolLevel::Save(UYRSaveGame& Into) const
{
	Into.MapPrint = static_cast<int64>(yr::school::Print(*School));
	Into.Changed.Reset();
	Into.Changed.Add(Works.minutes);
}

void UYRSchoolLevel::SetTime(double Minutes)
{
	SunTime = Minutes;
	Sun = yr::school::SunAt(Minutes);
	Library->SetSun(FVector(Sun.to.x, Sun.to.z, Sun.to.y), Colour(Sun.lux, Sun.r, Sun.g, Sun.b), Colour(Sun.sky.much, Sun.sky.r, Sun.sky.g, Sun.sky.b));
}

void UYRSchoolLevel::Open(AYRLightRig* InRig, UYRMaterialLibrary* InLibrary, UAudioComponent* InHum, USoundAttenuation* InRange)
{
	Library = InLibrary;
	SetTime(Works.shown); // before the lamps are asked for their power
	Super::Open(InRig, InLibrary, InHum, InRange);
	DoorOpen = Works.open ? 1.0 : 0.0;
	for (int32 K = 0; K < 2; ++K)
	{
		FActorSpawnParameters P;
		P.Name = MakeUniqueObjectName(GetWorld()->PersistentLevel, AYRPlanDoor::StaticClass(), TEXT("YRSchoolDoor"));
		Doors[K] = GetWorld()->SpawnActor<AYRPlanDoor>(AYRPlanDoor::StaticClass(), FTransform::Identity, P);
		if (!Doors[K]) continue;
		Doors[K]->Build(yr::mesh::BuildSchoolDoor(*School, K), Library);
		Doors[K]->Swing(DoorOpen);
	}
	ShownHands = Works.shown;
	if (Doors[0]) Doors[0]->Fit(0, yr::mesh::BuildSchoolClock(*School, ShownHands));
	const auto Voice = [&](const TCHAR* Name, yr::plan::P2 At)
	{
		if (USoundBase* Sound = Library->Find(Name))
			if (UAudioComponent* Plays = UGameplayStatics::SpawnSoundAtLocation(this, Sound, YRConv::ToUE(At.x, At.z, 1.2), FRotator::ZeroRotator, 0.5f, 1.f, 0.f, Range, nullptr, false))
				Voices.Add(Plays);
	};
	for (const yr::plan::P2& At : School->organs) Voice(TEXT("S_YRSchoolOrgan"), At);
	for (size_t K = 0; K < Map->lamps.size(); ++K)
		if (School->dayOf[K] == yr::school::kSkyLamp) Voice(TEXT("S_YRSchoolChildren"), {Map->lamps[K].x, Map->lamps[K].z});
	UE_LOG(LogYRSchool, Log, TEXT("The shutters: at (%.0f, %.0f); the clock at (%.0f, %.0f), %.0f m of walking away"),
		School->door.x * YRConv::M, School->door.z * YRConv::M, School->clock.x * YRConv::M, School->clock.z * YRConv::M, School->clockWalk);
}

void UYRSchoolLevel::Close()
{
	for (UAudioComponent* Plays : Voices) if (Plays) { Plays->Stop(); Plays->DestroyComponent(); }
	Voices.Reset();
	for (TObjectPtr<AYRPlanDoor>& Door : Doors) { if (Door) Door->Destroy(); Door = nullptr; }
	Super::Close();
}

void UYRSchoolLevel::Tick(APawn* Pawn, const yr::Camera2D& Cam, float DeltaSeconds)
{
	Super::Tick(Pawn, Cam, DeltaSeconds);
	TickClock(DeltaSeconds, Cam);
	Listen(Cam, DeltaSeconds);
}

void UYRSchoolLevel::TickClock(float DeltaSeconds, const yr::Camera2D& Cam)
{
	const auto Play = [&](const TCHAR* Name, double X, double Z, double Y, float Volume)
	{ if (USoundBase* Sound = Library->Find(Name)) UGameplayStatics::PlaySoundAtLocation(this, Sound, YRConv::ToUE(X, Z, Y), Volume, 1.f, 0.f, Range); };
	const bool bRested = Works.Tick(DeltaSeconds, School->week);
	if (Works.shown != ShownHands)
	{
		ShownHands = Works.shown;
		if (Doors[0]) Doors[0]->Fit(0, yr::mesh::BuildSchoolClock(*School, ShownHands));
		SetTime(ShownHands);
		PowerChanged(); // what comes in by the windows
	}
	if (bRested)
	{
		// every clock in the building follows, and the dial over the way out
		StateChanged();
		const int32 Porch = Map->FloorAt(yr::plan::P2{School->door.x - 0.7 * FMath::Cos(School->door.turn), School->door.z - 0.7 * FMath::Sin(School->door.turn)});
		for (const int32 C : ChunksUp())
		{
			bool bDial = Porch >= 0 && Map->ChunkOf(Porch) == C;
			for (int H : School->dressing[static_cast<size_t>(C)].hung) bDial |= School->hung[static_cast<size_t>(H)].kind == yr::school::Hung::Dial;
			if (bDial) Renew(C);
		}
		if (Works.open)
		{
			if (USoundBase* Bell = Library->Find(TEXT("S_YRSchoolBell"))) UGameplayStatics::PlaySound2D(this, Bell, 0.45f); // it rings in every corridor
			Play(TEXT("S_YRSchoolDoors"), School->door.x, School->door.z, 1.4, 1.f);
		}
		else
		{
			Strokes = yr::school::Over(School->week, Works.minutes);
			NextStroke = Time;
		}
	}
	if (Strokes > 0 && Time >= NextStroke)
	{
		--Strokes;
		NextStroke = Time + kStrokeSeconds;
		Play(TEXT("S_YRSchoolStrike"), School->clock.x, School->clock.z, 2.7, 0.9f);
	}
	if (Works.open && DoorOpen < 1.0)
	{
		DoorOpen = FMath::Min(1.0, DoorOpen + DeltaSeconds / kLeafSeconds);
		for (AYRPlanDoor* Door : Doors) if (Door) Door->Swing(Eased(DoorOpen));
	}
}

void UYRSchoolLevel::Listen(const yr::Camera2D& Cam, float DeltaSeconds)
{
	const yr::plan::P2 Here{Cam.x, Cam.z};
	if (yr::plan::Length(Here - Stood) > 0.25) { Stood = Here; Still = 0; }
	else Still += DeltaSeconds;
	const double To = Works.open ? -1.0 : Still > 3.0 ? 1.0 : 0.0;
	Hush = To > Hush ? FMath::Min(To, Hush + 0.12 * DeltaSeconds) : FMath::Max(To, Hush - 0.6 * DeltaSeconds);
	const float Volume = static_cast<float>(Hush < 0.0 ? 0.30 * (1.0 + Hush) : 0.30 + 0.70 * Hush);
	for (UAudioComponent* Plays : Voices) if (Plays) Plays->SetVolumeMultiplier(FMath::Max(0.001f, Volume));
}

FVector UYRSchoolLevel::StartLocation() const { return YRConv::ToUE(School->start.x, School->start.z, 0.0) + FVector(0, 0, 100); }
FRotator UYRSchoolLevel::StartRotation() const { return FRotator(0.f, static_cast<float>(YRConv::YawToUE(School->start.yaw)), 0.f); }

FYRChunkJob UYRSchoolLevel::ChunkWork(int32 Chunk) const { return [Made = Held, Chunk, Minutes = Works.minutes]() { return yr::mesh::BuildSchoolChunk(In(Made), Chunk, Minutes); }; }

const TCHAR* UYRSchoolLevel::StepAt(yr::plan::P2 At) const
{
	const int32 Shape = Map->FloorAt(At);
	switch (Shape < 0 ? -1 : Map->shapes[static_cast<size_t>(Shape)].kind)
	{
	case yr::school::Class: case yr::school::Odd: case yr::school::Store: case yr::school::Staff: case yr::school::Clock: case yr::school::Library: case yr::school::Gym: case yr::school::Assembly: return TEXT("S_YRPlankStep");
	case yr::school::Yard: return TEXT("S_YRStepConcrete");
	default: return nullptr;
	}
}

float UYRSchoolLevel::LampPower(int32 Lamp) const
{
	const double Full = Map->lamps[static_cast<size_t>(Lamp)].power;
	return static_cast<float>(School->dayOf[static_cast<size_t>(Lamp)] == -1 ? Full : Full * yr::school::Daylight(*School, Lamp, Sun).much);
}

bool UYRSchoolLevel::HasGlass(int32 Lamp) const { return School->dayOf[static_cast<size_t>(Lamp)] == -1; } // the others are windows, and the sky

FVector2D UYRSchoolLevel::LampSize(int32 Lamp) const
{
	const int32 Day = School->dayOf[static_cast<size_t>(Lamp)];
	if (Day == -1) return Style.SourceCm;
	if (Day == yr::school::kSkyLamp) return FVector2D(500.0, 500.0);
	const yr::school::Window& W = School->windows[static_cast<size_t>(Day)];
	return FVector2D(FMath::Min(600.0, (W.count * yr::school::kPitch - 1.0) * YRConv::M), (yr::school::HeadOf(Map->shapes[static_cast<size_t>(W.shape)].kind) - yr::school::kSill) * YRConv::M);
}

FLinearColor UYRSchoolLevel::LampColour(int32 Lamp) const
{
	if (School->dayOf[static_cast<size_t>(Lamp)] == -1) return Style.Warm;
	const yr::school::Light L = yr::school::Daylight(*School, Lamp, Sun);
	return Colour(1.0, L.r, L.g, L.b);
}

FString UYRSchoolLevel::AimHint(const FVector& Eye, const FVector& Look) const
{
	if (Works.open || yr::school::AimedAt(*School, Core(Eye, YRConv::M), Core(Look, 1.0)) == yr::school::Part::None) return FString();
	return FString(TEXT("Left click / E: turn the wheel"));
}

void UYRSchoolLevel::Use(const FVector& Eye, const FVector& Look)
{
	const yr::school::Part Wheel = yr::school::AimedAt(*School, Core(Eye, YRConv::M), Core(Look, 1.0));
	if (Works.open || Wheel == yr::school::Part::None) return;
	Works.Turn(Wheel);
	Strokes = 0;
	const yr::school::V3 At = yr::school::PlaceOf(*School, Wheel);
	if (USoundBase* Sound = Library->Find(TEXT("S_YRSchoolWheel"))) UGameplayStatics::PlaySoundAtLocation(this, Sound, YRConv::ToUE(At.x, At.z, At.y), 0.7f, Wheel == yr::school::Part::Hours ? 0.86f : 1.12f, 0.f, Range);
}

bool UYRSchoolLevel::IsPastWayOut(const FVector& Where) const
{
	double X, Z;
	YRConv::FromUE(Where, X, Z);
	return DoorOpen > 0.6 && yr::school::PastDoor(*School, X, Z);
}

FString UYRSchoolLevel::DebugText() const
{
	const auto Clock = [](int32 Minutes) { return FString::Printf(TEXT("%02d:%02d"), 6 + Minutes / 60, Minutes % 60); };
	return FString::Printf(TEXT("level4 seed %u | shutters (%.0f, %.0f) %s | clock (%.0f, %.0f) at %s, lessons end %s\n"), School->seed,
		School->door.x * YRConv::M, School->door.z * YRConv::M, Works.open ? TEXT("open") : TEXT("shut"), School->clock.x * YRConv::M, School->clock.z * YRConv::M,
		*Clock(Works.minutes), *Clock(School->week.Right())) + Super::DebugText();
}
