#include "YRHotelLevel.h"

#include <algorithm>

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
#include "Mesh/YRHotelMesh.h"

DEFINE_LOG_CATEGORY_STATIC(LogYRInn, Log, All);

namespace
{
	yr::hotel::V3 Core(const FVector& V, double Scale) { return {V.X / Scale, V.Z / Scale, V.Y / Scale}; }
	FVector ToUE(const yr::hotel::V3& P) { return YRConv::ToUE(P.x, P.z, P.y); }
	double Eased(double T) { return T * T * (3.0 - 2.0 * T); }
}

void UYRHotelLevel::Take(const FYRMapPtr& InMap)
{
	Super::Take(InMap);
	Inn = &In(InMap);
	Map = &Inn->map;
	Keeper = yr::hotel::Keeper();
	Falter = yr::hotel::Falter();
	const FYRPlanLighting& L = UYRSettings::Get().InnLight;
	Style.Lumens = L.Lumens;
	Style.RadiusCm = L.RadiusCm;
	Style.BounceFraction = L.BounceFraction;
	Style.MinUnshadowedCm = L.MinUnshadowedRadiusCm;
	Style.AmbientLux = L.AmbientLux;
	Style.RealGain = L.RealGain;
	Style.RealFill = L.RealFill;
	Style.RealStops = L.RealStops;
	Style.RiseM = 0.16; // above the brass that holds the glass
	Style.SightM = 40.0;
	Style.HumVolume = 0.f; // bulbs do not hum
	Style.RoomVolume = 0.55f;
	Style.WhiteTemp = 5900.f;
	Style.DropM = 0.12;
	Style.SourceCm = FVector2D(10.0, 10.0);
	Style.Warm = Style.Cold = FLinearColor(1.f, 0.86f, 0.64f);
	Style.Floor = FLinearColor(1.f, 0.88f, 0.76f); // carpet and parquet
	Style.Ambient = FLinearColor(1.f, 0.93f, 0.80f);
}

bool UYRHotelLevel::Restore(const UYRSaveGame& From)
{
	Keeper = yr::hotel::Keeper();
	if (From.MapPrint != static_cast<int64>(yr::hotel::Print(*Inn))) return false;
	for (int32 K = 0; K < From.Changed.Num(); ++K)
	{
		const int32 Thing = From.Changed[K];
		const int32 Lamp = yr::hotel::LampOf(Thing), Picture = yr::hotel::PictureOf(Thing);
		const bool bThere = (Lamp >= 0 && static_cast<size_t>(Lamp) < Map->lamps.size() && Map->lamps[static_cast<size_t>(Lamp)].within) ||
			(Picture >= 0 && static_cast<size_t>(Picture) < Inn->pictures.size());
		if (bThere && !Keeper.Untidy(Thing)) Keeper.Touch(Thing);
	}
	return true;
}

void UYRHotelLevel::Save(UYRSaveGame& Into) const
{
	Into.MapPrint = static_cast<int64>(yr::hotel::Print(*Inn));
	Into.Changed.Reset();
	for (int Thing : Keeper.queue) Into.Changed.Add(Thing);
}

void UYRHotelLevel::Open(AYRLightRig* InRig, UYRMaterialLibrary* InLibrary, UAudioComponent* InHum, USoundAttenuation* InRange)
{
	Super::Open(InRig, InLibrary, InHum, InRange);
	FActorSpawnParameters P;
	P.Name = MakeUniqueObjectName(GetWorld()->PersistentLevel, AYRPlanDoor::StaticClass(), TEXT("YRInnDoor"));
	Door = GetWorld()->SpawnActor<AYRPlanDoor>(AYRPlanDoor::StaticClass(), FTransform::Identity, P);
	if (Door)
	{
		Door->Build(yr::mesh::BuildHotelDoor(*Inn), Library);
		Door->Fit(0, yr::mesh::BuildHotelFrame(*Inn));
		Door->Wall(yr::mesh::BuildHotelBlank(*Inn));
		Door->Hide(!Falter.There());
		Door->Swing(Eased(Falter.open));
	}
	if (USoundBase* Waltz = Library->Find(TEXT("S_YRInnWaltz")))
		for (const yr::plan::P2& At : Inn->music)
			if (UAudioComponent* Plays = UGameplayStatics::SpawnSoundAtLocation(this, Waltz, YRConv::ToUE(At.x, At.z, 1.0), FRotator::ZeroRotator, 0.5f, 1.f, 0.f, Range, nullptr, false))
				Music.Add(Plays);
	UE_LOG(LogYRInn, Log, TEXT("The dark door: at (%.0f, %.0f), %.0f m of walking away; %d lamps falter before it"),
		Inn->door.x * YRConv::M, Inn->door.z * YRConv::M, Inn->doorWalk, static_cast<int32>(Inn->faltering.size()));
}

void UYRHotelLevel::Close()
{
	for (UAudioComponent* Plays : Music) if (Plays) { Plays->Stop(); Plays->DestroyComponent(); }
	Music.Reset();
	if (Door) Door->Destroy();
	Door = nullptr;
	Super::Close();
}

void UYRHotelLevel::Changed(int32 Thing)
{
	const FVector At = ToUE(yr::hotel::PlaceOf(*Inn, Thing));
	const TCHAR* Heard = TEXT("S_YRInnTidy");
	StateChanged();
	if (yr::hotel::LampOf(Thing) >= 0)
	{
		Heard = TEXT("S_YRInnSwitch");
		PowerChanged();
	}
	else if (const int32 Picture = yr::hotel::PictureOf(Thing); Picture >= 0) Renew(Map->ChunkOf(Inn->pictures[static_cast<size_t>(Picture)].shape));
	if (USoundBase* Sound = Library->Find(Heard)) UGameplayStatics::PlaySoundAtLocation(this, Sound, At, 0.6f, FMath::FRandRange(0.94f, 1.06f), 0.f, Range);
}

void UYRHotelLevel::Tick(APawn* Pawn, const yr::Camera2D& Cam, float DeltaSeconds)
{
	Super::Tick(Pawn, Cam, DeltaSeconds);
	const int32 Next = Keeper.Next();
	const int32 Right = Keeper.Tick(DeltaSeconds, Next >= 0 && yr::hotel::InView(*Inn, Next, Cam));
	if (Right >= 0) Changed(Right);
	// the lamps before one wall go down and up together, and in the dark between there is a door
	const bool bWas = Falter.There();
	const double WasOpen = Falter.open, WasLight = Falter.Light();
	Falter.Tick(DeltaSeconds, FMath::Sqrt(FMath::Square(Cam.x - Inn->door.x) + FMath::Square(Cam.z - Inn->door.z)));
	if (Door && bWas != Falter.There()) Door->Hide(!Falter.There());
	if (Door && WasOpen != Falter.open) Door->Swing(Eased(Falter.open));
	if (Door && WasOpen <= 0.0 && Falter.open > 0.0)
		if (USoundBase* Creak = Library->Find(TEXT("S_YRSchoolDoors"))) UGameplayStatics::PlaySoundAtLocation(this, Creak, YRConv::ToUE(Inn->door.x, Inn->door.z, 1.1), 0.8f, 1.f, 0.f, Range);
	Click -= DeltaSeconds;
	if (WasLight - Falter.Light() > 0.12 && Click <= 0.0)
	{
		Click = 0.35;
		if (USoundBase* Sound = Library->Find(TEXT("S_YRInnSwitch"))) UGameplayStatics::PlaySoundAtLocation(this, Sound, YRConv::ToUE(Inn->face.x, Inn->face.z, 2.2), 0.55f, FMath::FRandRange(0.86f, 1.1f), 0.f, Range);
	}
	// the more there is to be put right, the more slowly the waltz goes
	const float Pitch = 1.f - 0.012f * FMath::Min(12, static_cast<int32>(Keeper.queue.size()));
	for (UAudioComponent* Plays : Music) if (Plays && Plays->PitchMultiplier != Pitch) Plays->SetPitchMultiplier(Pitch);
}

FVector UYRHotelLevel::StartLocation() const { return YRConv::ToUE(Inn->start.x, Inn->start.z, 0.0) + FVector(0, 0, 100); }
FRotator UYRHotelLevel::StartRotation() const { return FRotator(0.f, static_cast<float>(YRConv::YawToUE(Inn->start.yaw)), 0.f); }

FYRChunkJob UYRHotelLevel::ChunkWork(int32 Chunk) const { return [Made = Held, Chunk, Now = Keeper]() { return yr::mesh::BuildHotelChunk(In(Made), Chunk, Now); }; }

const TCHAR* UYRHotelLevel::StepAt(yr::plan::P2 At) const
{
	const int32 Shape = Map->FloorAt(At);
	switch (Shape < 0 ? -1 : Map->shapes[static_cast<size_t>(Shape)].kind)
	{
	case yr::hotel::Dining: case yr::hotel::Ball: case yr::hotel::Doorway: case yr::hotel::WayOut: return TEXT("S_YRPlankStep");
	case yr::hotel::Bath: return TEXT("S_YRStepTile");
	default: return nullptr;
	}
}

float UYRHotelLevel::LampPower(int32 Lamp) const
{
	return Keeper.Untidy(yr::hotel::LampThing(Lamp)) ? 0.f : FMath::Min(1.f, static_cast<float>(Map->lamps[static_cast<size_t>(Lamp)].power));
}

float UYRHotelLevel::LampNow(int32 Lamp) const
{
	const float Now = UYRPlanLevel::LampNow(Lamp);
	return std::find(Inn->faltering.begin(), Inn->faltering.end(), static_cast<int>(Lamp)) == Inn->faltering.end() ? Now : Now * static_cast<float>(Falter.Light());
}

FVector2D UYRHotelLevel::LampSize(int32 Lamp) const { return Map->lamps[static_cast<size_t>(Lamp)].within ? Style.SourceCm : FVector2D(40.0, 40.0); } // a single bell, a cluster of them

FString UYRHotelLevel::AimHint(const FVector& Eye, const FVector& Look) const
{
	const int32 Thing = yr::hotel::AimedAt(*Inn, Core(Eye, YRConv::M), Core(Look, 1.0));
	if (Thing < 0) return FString();
	const bool bUntidy = Keeper.Untidy(Thing);
	if (yr::hotel::LampOf(Thing) >= 0) return FString(bUntidy ? TEXT("Left click / E: light the lamp") : TEXT("Left click / E: put the lamp out"));
	return FString(bUntidy ? TEXT("Left click / E: straighten the picture") : TEXT("Left click / E: tilt the picture"));
}

void UYRHotelLevel::Use(const FVector& Eye, const FVector& Look)
{
	const int32 Thing = yr::hotel::AimedAt(*Inn, Core(Eye, YRConv::M), Core(Look, 1.0));
	if (Thing < 0) return;
	Keeper.Touch(Thing);
	Changed(Thing);
}

bool UYRHotelLevel::IsPastWayOut(const FVector& Where) const
{
	double X, Z;
	YRConv::FromUE(Where, X, Z);
	return Falter.open > 0.6 && yr::hotel::PastDoor(*Inn, X, Z);
}

FString UYRHotelLevel::DebugText() const
{
	return FString::Printf(TEXT("level3 seed %u | door (%.0f, %.0f) %s | %.1f s into the round | out of order %d, next in %.0f s\n"), Inn->seed,
		Inn->door.x * YRConv::M, Inn->door.z * YRConv::M, Falter.There() ? TEXT("there") : TEXT("only wall"), Falter.t,
		static_cast<int32>(Keeper.queue.size()), yr::hotel::kTidySeconds - Keeper.done) + Super::DebugText();
}
