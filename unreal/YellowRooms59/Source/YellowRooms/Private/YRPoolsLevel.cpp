#include "YRPoolsLevel.h"

#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "YRConvert.h"
#include "YRMaterialLibrary.h"
#include "YRSaveGame.h"
#include "YRSettings.h"
#include "Mesh/YRPoolsMesh.h"

DEFINE_LOG_CATEGORY_STATIC(LogYRBaths, Log, All);

namespace
{
	/** One leg after the other (m), and from how far off the next place is made ready (m). */
	constexpr double kStride = 0.82, kNearM = 45.0;
	FLinearColor Colour(double Much, double R, double G, double B) { return FLinearColor(static_cast<float>(Much * R), static_cast<float>(Much * G), static_cast<float>(Much * B)); }
}

void UYRPoolsLevel::Take(const FYRMapPtr& InMap)
{
	Super::Take(InMap);
	Baths = &In(InMap);
	Map = &Baths->map;
	WindowOf.assign(Map->lamps.size(), -1);
	for (size_t K = 0; K < Baths->windows.size(); ++K)
		if (Baths->windows[K].lamp >= 0) WindowOf[static_cast<size_t>(Baths->windows[K].lamp)] = static_cast<int>(K);
	const FYRPlanLighting& L = UYRSettings::Get().PoolLight;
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
	Style.RoomVolume = 0.7f;
	Style.WhiteTemp = 6500.f;
	Style.DropM = 0.12;
	Style.SourceCm = FVector2D(28.0, 28.0);
	Style.Cold = FLinearColor(1.f, 0.97f, 0.88f);
	Style.Warm = FLinearColor(1.f, 0.90f, 0.74f); // what a window lets in
	Style.Floor = FLinearColor(1.f, 0.96f, 0.88f);
	Style.Ambient = FLinearColor(1.f, 0.99f, 0.92f);
	bNear = bWas = bUnder = false;
}

bool UYRPoolsLevel::Restore(const UYRSaveGame& From) { return From.MapPrint == static_cast<int64>(yr::pools::Print(*Baths)); }

void UYRPoolsLevel::Save(UYRSaveGame& Into) const
{
	Into.MapPrint = static_cast<int64>(yr::pools::Print(*Baths));
	Into.Changed.Reset();
}

void UYRPoolsLevel::Open(AYRLightRig* InRig, UYRMaterialLibrary* InLibrary, UAudioComponent* InHum, USoundAttenuation* InRange)
{
	Super::Open(InRig, InLibrary, InHum, InRange);
	const yr::school::Sun Sun = yr::pools::Day();
	Library->SetSun(FVector(Sun.to.x, Sun.to.z, Sun.to.y), Colour(Sun.lux, Sun.r, Sun.g, Sun.b), Colour(Sun.sky.much, Sun.sky.r, Sun.sky.g, Sun.sky.b));
	if (USoundBase* Loop = Library->Find(TEXT("S_YRLapLoop"))) Lapping = UGameplayStatics::CreateSound2D(this, Loop, 1.f, 1.f, 0.f, nullptr, true, false);
	if (Lapping)
	{
		Lapping->SetVolumeMultiplier(0.f);
		Lapping->Play();
	}
	Moving = 0.f;
	NextNoise = Time + 9.0;
	UE_LOG(LogYRBaths, Log, TEXT("The ripples start at (%.0f, %.0f), %.0f m of walking away; %d halls, %.0f%% of the floor under water"),
		Baths->door.x * YRConv::M, Baths->door.z * YRConv::M, Baths->walk, Baths->rooms, Baths->wet * 100.0);
}

void UYRPoolsLevel::Close()
{
	if (Lapping) { Lapping->Stop(); Lapping->DestroyComponent(); }
	Lapping = nullptr;
	Super::Close();
}

void UYRPoolsLevel::Tick(APawn* Pawn, const yr::Camera2D& Cam, float DeltaSeconds)
{
	Super::Tick(Pawn, Cam, DeltaSeconds);
	const yr::plan::P2 Here{Cam.x, Cam.z};
	bNear = yr::plan::Length(Here - yr::plan::P2{Baths->door.x, Baths->door.z}) < kNearM;
	Wade(Pawn, Here, DeltaSeconds);
	const bool bNow = yr::pools::PastDoor(*Baths, Cam.x, Cam.z);
	if (bNow && !bUnder)
		if (USoundBase* Closes = Library->Find(TEXT("S_YRPoolUnder"))) UGameplayStatics::PlaySound2D(this, Closes, 1.f);
	bUnder = bNow;
}

void UYRPoolsLevel::Wade(const APawn* Pawn, yr::plan::P2 Here, float DeltaSeconds)
{
	const int32 Shape = Map->FloorAt(Here);
	const int32 Water = Shape >= 0 ? Baths->waterOf[static_cast<size_t>(Shape)] : -1;
	float Now = 0.f;
	if (Water >= 0)
	{
		const yr::pools::Ripples R = yr::pools::At(*Baths, Water, Here);
		Now = static_cast<float>(FMath::Clamp(R.first.high + R.second.high, 0.0, 1.0));
	}
	Moving += (Now - Moving) * FMath::Min(1.f, DeltaSeconds * 1.6f);
	if (Lapping) Lapping->SetVolumeMultiplier(0.55f * Moving);
	const double Went = bWas ? yr::plan::Length(Here - Was) : 0.0;
	Was = Here;
	bWas = true;
	if (Water < 0 || Went > 2.0) { Strode = 0; return; } // on dry tiles, or carried through a fold
	Strode += Went;
	if (Strode < kStride) return;
	Strode = 0;
	static const TCHAR* const Names[] = {TEXT("S_YRWadeA"), TEXT("S_YRWadeC"), TEXT("S_YRWadeB")};
	Step = (Step + 1 + FMath::RandRange(0, 1)) % 3; // never the same twice
	if (USoundBase* Sound = Library->Find(Names[Step]))
		UGameplayStatics::PlaySoundAtLocation(this, Sound, Pawn->GetActorLocation() - FVector(0, 0, 60), 0.5f, FMath::FRandRange(0.92f, 1.08f), 0.f, Range);
}

void UYRPoolsLevel::Noises(const yr::Camera2D& Cam)
{
	if (Time < NextNoise) return;
	NextNoise = Time + FMath::FRandRange(7.0, 26.0);
	Somewhere(Cam, 6.0, 20.0, yr::pools::kWater, Library->Find(FMath::FRandRange(0.f, 1.f) < 0.85f ? TEXT("S_YRPoolDrop") : TEXT("S_YRWadeB")), 0.5f);
}

FVector UYRPoolsLevel::StartLocation() const { return YRConv::ToUE(Baths->start.x, Baths->start.z, Baths->FloorHeight({Baths->start.x, Baths->start.z})) + FVector(0, 0, 100); }
FRotator UYRPoolsLevel::StartRotation() const { return FRotator(0.f, static_cast<float>(YRConv::YawToUE(Baths->start.yaw)), 0.f); }

FYRChunkJob UYRPoolsLevel::ChunkWork(int32 Chunk) const { return [Made = Held, Chunk]() { return yr::mesh::BuildPoolsChunk(In(Made), Chunk); }; }
std::vector<yr::mesh::TurnedBox> UYRPoolsLevel::GroundBoxes() const { return yr::mesh::PoolsGround(*Baths); }

float UYRPoolsLevel::LampPower(int32 Lamp) const { return static_cast<float>(Map->lamps[static_cast<size_t>(Lamp)].power); }

FVector2D UYRPoolsLevel::LampSize(int32 Lamp) const
{
	const int32 Row = WindowOf[static_cast<size_t>(Lamp)];
	if (Row < 0) return Style.SourceCm;
	const yr::pools::Window& W = Baths->windows[static_cast<size_t>(Row)];
	return FVector2D(FMath::Min(600.0, (W.count * yr::school::kPitch - 1.0) * YRConv::M), (W.head - yr::school::kSill) * YRConv::M);
}

bool UYRPoolsLevel::IsPastWayOut(const FVector& Where) const
{
	double X, Z;
	YRConv::FromUE(Where, X, Z);
	return yr::pools::PastDoor(*Baths, X, Z);
}

FString UYRPoolsLevel::DebugText() const
{
	return FString::Printf(TEXT("level7 seed %u | the way on (%.0f, %.0f) | the water here moves %.2f\n"), Baths->seed, Baths->door.x * YRConv::M, Baths->door.z * YRConv::M, Moving) + Super::DebugText();
}
