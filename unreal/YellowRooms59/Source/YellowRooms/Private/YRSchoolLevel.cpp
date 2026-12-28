#include "YRSchoolLevel.h"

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
#include "Mesh/YRSchoolMesh.h"

DEFINE_LOG_CATEGORY_STATIC(LogYRSchool, Log, All);

namespace
{
	FLinearColor Colour(double Much, double R, double G, double B) { return FLinearColor(static_cast<float>(Much * R), static_cast<float>(Much * G), static_cast<float>(Much * B)); }
}

void UYRSchoolLevel::Take(const FYRMapPtr& InMap)
{
	Super::Take(InMap);
	School = &In(InMap);
	Map = &School->map;
	Bell = yr::school::Bell();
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
	Bell = yr::school::Bell();
	if (From.MapPrint != static_cast<int64>(yr::school::Print(*School))) return false;
	if (From.Changed.Num() != 2 || From.Changed[0] < 0 || static_cast<size_t>(From.Changed[0]) >= School->stairs.size()) return true;
	Bell.here = From.Changed[0];
	Bell.times = FMath::Max(0, From.Changed[1]);
	return true;
}

void UYRSchoolLevel::Save(UYRSaveGame& Into) const
{
	Into.MapPrint = static_cast<int64>(yr::school::Print(*School));
	Into.Changed.Reset();
	Into.Changed.Add(Bell.here);
	Into.Changed.Add(Bell.times);
}

void UYRSchoolLevel::Open(AYRLightRig* InRig, UYRMaterialLibrary* InLibrary, UAudioComponent* InHum, USoundAttenuation* InRange)
{
	Library = InLibrary;
	// before the lamps are asked for their power
	Sun = yr::school::SunAt(yr::school::kStopped);
	Library->SetSun(FVector(Sun.to.x, Sun.to.z, Sun.to.y), Colour(Sun.lux, Sun.r, Sun.g, Sun.b), Colour(Sun.sky.much, Sun.sky.r, Sun.sky.g, Sun.sky.b));
	Super::Open(InRig, InLibrary, InHum, InRange);
	Afar = NewObject<USoundAttenuation>(this);
	YRAcoustics::Shape(*Afar, 300.f, 9000.f); // through many corridors
	const auto Stand = [&](const TCHAR* Name)
	{
		FActorSpawnParameters P;
		P.Name = MakeUniqueObjectName(GetWorld()->PersistentLevel, AYRPlanDoor::StaticClass(), Name);
		AYRPlanDoor* Made = GetWorld()->SpawnActor<AYRPlanDoor>(AYRPlanDoor::StaticClass(), FTransform::Identity, P);
		if (Made) Made->Furnish(Library);
		return Made;
	};
	for (size_t K = 0; K < School->stairs.size(); ++K)
	{
		AYRPlanDoor* End = Stand(TEXT("YRSchoolStairs"));
		Ends.Add(End);
		if (!End) continue;
		End->Fit(0, yr::mesh::BuildStairsFrame(*School, static_cast<int>(K)));
		End->Wall(yr::mesh::BuildStairsBlank(*School, static_cast<int>(K)));
	}
	ShowStairs();
	Clock = Stand(TEXT("YRSchoolClock"));
	if (Clock) Clock->Fit(0, yr::mesh::BuildSchoolClock(*School, yr::school::kStopped));
	const auto Voice = [&](const TCHAR* Name, yr::plan::P2 At)
	{
		if (USoundBase* Sound = Library->Find(Name))
			if (UAudioComponent* Plays = UGameplayStatics::SpawnSoundAtLocation(this, Sound, YRConv::ToUE(At.x, At.z, 1.2), FRotator::ZeroRotator, 0.5f, 1.f, 0.f, Range, nullptr, false))
				Voices.Add(Plays);
	};
	for (const yr::plan::P2& At : School->organs) Voice(TEXT("S_YRSchoolOrgan"), At);
	for (size_t K = 0; K < Map->lamps.size(); ++K)
		if (School->dayOf[K] == yr::school::kSkyLamp) Voice(TEXT("S_YRSchoolChildren"), {Map->lamps[K].x, Map->lamps[K].z});
	const yr::school::Stairs& First = School->stairs[static_cast<size_t>(Bell.here)];
	UE_LOG(LogYRSchool, Log, TEXT("The stairs: at (%.0f, %.0f), %.0f m of walking away, one of %d corridors' ends"), First.face.x * YRConv::M, First.face.z * YRConv::M, First.walk, Ends.Num());
}

void UYRSchoolLevel::Close()
{
	for (UAudioComponent* Plays : Voices) if (Plays) { Plays->Stop(); Plays->DestroyComponent(); }
	Voices.Reset();
	for (AYRPlanDoor* End : Ends) if (End) End->Destroy();
	Ends.Reset();
	if (Clock) Clock->Destroy();
	Clock = nullptr;
	Super::Close();
}

void UYRSchoolLevel::Tick(APawn* Pawn, const yr::Camera2D& Cam, float DeltaSeconds)
{
	Super::Tick(Pawn, Cam, DeltaSeconds);
	const yr::school::Bell::What Now = Bell.Tick(*School, Cam, DeltaSeconds);
	if (Now == yr::school::Bell::What::Gone) ShowStairs();
	if (Now == yr::school::Bell::What::Rings)
	{
		const yr::school::Stairs& At = School->stairs[static_cast<size_t>(Bell.here)];
		if (USoundBase* Sound = Library->Find(TEXT("S_YRSchoolHandBell")))
			UGameplayStatics::PlaySoundAtLocation(this, Sound, YRConv::ToUE(At.face.x + At.in.x, At.face.z + At.in.z, 1.1), 1.f, FMath::FRandRange(0.985f, 1.015f), 0.f, Afar);
	}
	Listen(Cam, DeltaSeconds);
}

void UYRSchoolLevel::ShowStairs()
{
	for (int32 K = 0; K < Ends.Num(); ++K) if (Ends[K]) Ends[K]->Hide(K != Bell.here);
	PowerChanged(); // the lamp over them
}

void UYRSchoolLevel::Listen(const yr::Camera2D& Cam, float DeltaSeconds)
{
	const yr::plan::P2 Here{Cam.x, Cam.z};
	if (yr::plan::Length(Here - Stood) > 0.25) { Stood = Here; Still = 0; }
	else Still += DeltaSeconds;
	const double To = Still > 3.0 ? 1.0 : 0.0;
	Hush = To > Hush ? FMath::Min(To, Hush + 0.12 * DeltaSeconds) : FMath::Max(To, Hush - 0.6 * DeltaSeconds);
	const float Volume = static_cast<float>(0.30 + 0.70 * Hush);
	for (UAudioComponent* Plays : Voices) if (Plays) Plays->SetVolumeMultiplier(FMath::Max(0.001f, Volume));
}

FVector UYRSchoolLevel::StartLocation() const { return YRConv::ToUE(School->start.x, School->start.z, 0.0) + FVector(0, 0, 100); }
FRotator UYRSchoolLevel::StartRotation() const { return FRotator(0.f, static_cast<float>(YRConv::YawToUE(School->start.yaw)), 0.f); }

FYRChunkJob UYRSchoolLevel::ChunkWork(int32 Chunk) const { return [Made = Held, Chunk]() { return yr::mesh::BuildSchoolChunk(In(Made), Chunk, yr::school::kStopped); }; }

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
	const int32 Over = School->under[static_cast<size_t>(Lamp)];
	if (Over >= 0 && Over != Bell.here) return 0.f;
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

bool UYRSchoolLevel::IsPastWayOut(const FVector& Where) const
{
	double X, Z;
	YRConv::FromUE(Where, X, Z);
	return yr::school::PastDoor(*School, Bell.here, X, Z);
}

FString UYRSchoolLevel::DebugText() const
{
	const yr::school::Stairs& At = School->stairs[static_cast<size_t>(Bell.here)];
	return FString::Printf(TEXT("level4 seed %u | stairs %d of %d (%.0f, %.0f), gone %d times%s\n"), School->seed, Bell.here, Ends.Num(),
		At.face.x * YRConv::M, At.face.z * YRConv::M, Bell.times, Bell.seen ? TEXT(", seen") : TEXT("")) + Super::DebugText();
}
