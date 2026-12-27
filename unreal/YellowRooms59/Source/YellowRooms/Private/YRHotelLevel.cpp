#include "YRHotelLevel.h"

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
	constexpr double kBoltSeconds = 0.45, kLeafSeconds = 2.4, kLeverSeconds = 0.35;
	yr::hotel::V3 Core(const FVector& V, double Scale) { return {V.X / Scale, V.Z / Scale, V.Y / Scale}; }
	FVector ToUE(const yr::hotel::V3& P) { return YRConv::ToUE(P.x, P.z, P.y); }
	double Toward(double From, double To, double Step) { return From < To ? FMath::Min(To, From + Step) : FMath::Max(To, From - Step); }
	double Eased(double T) { return T * T * (3.0 - 2.0 * T); }
}

void UYRHotelLevel::Take(const FYRMapPtr& InMap)
{
	Super::Take(InMap);
	Inn = &In(InMap);
	Map = &Inn->map;
	Keeper = yr::hotel::Keeper();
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
		const bool bThere = Thing == yr::hotel::kLever || (Lamp >= 0 && static_cast<size_t>(Lamp) < Map->lamps.size() && Map->lamps[static_cast<size_t>(Lamp)].within) ||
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
	Bolt = DoorOpen = Over = yr::hotel::DoorFree(Keeper) ? 1.0 : 0.0;
	ShownWaiting = static_cast<int32>(Keeper.queue.size());
	if (Door)
	{
		Door->Build(yr::mesh::BuildHotelDoor(*Inn), Library);
		Door->Fit(0, yr::mesh::BuildHotelBolt(*Inn, Bolt));
		Door->Fit(1, yr::mesh::BuildHotelLever(*Inn, Over, ShownWaiting));
		Door->Swing(DoorOpen);
	}
	if (USoundBase* Waltz = Library->Find(TEXT("S_YRInnWaltz")))
		for (const yr::plan::P2& At : Inn->music)
			if (UAudioComponent* Plays = UGameplayStatics::SpawnSoundAtLocation(this, Waltz, YRConv::ToUE(At.x, At.z, 1.0), FRotator::ZeroRotator, 0.5f, 1.f, 0.f, Range, nullptr, false))
				Music.Add(Plays);
	UE_LOG(LogYRInn, Log, TEXT("The dark door: at (%.0f, %.0f); its lever at (%.0f, %.0f), %.0f m of walking away"),
		Inn->door.x * YRConv::M, Inn->door.z * YRConv::M, Inn->lever.x * YRConv::M, Inn->lever.z * YRConv::M, Inn->leverWalk);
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
	if (Thing == yr::hotel::kLever)
	{
		Heard = TEXT("S_YRInnLever");
		if (USoundBase* Iron = Library->Find(TEXT("S_YRInnBolt")))
			UGameplayStatics::PlaySoundAtLocation(this, Iron, YRConv::ToUE(Inn->door.x, Inn->door.z, 1.1), 0.9f, 1.f, 0.f, Range);
	}
	else if (yr::hotel::LampOf(Thing) >= 0)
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
	PoseDoor(DeltaSeconds, Cam);
	// the more there is to be put right, the more slowly the waltz goes
	const float Pitch = 1.f - 0.012f * FMath::Min(12, static_cast<int32>(Keeper.queue.size()));
	for (UAudioComponent* Plays : Music) if (Plays && Plays->PitchMultiplier != Pitch) Plays->SetPitchMultiplier(Pitch);
}

void UYRHotelLevel::PoseDoor(float DeltaSeconds, const yr::Camera2D& Cam)
{
	if (!Door) return;
	const double To = yr::hotel::DoorFree(Keeper) ? 1.0 : 0.0;
	const int32 Waiting = static_cast<int32>(Keeper.queue.size());
	if (Over != To || Waiting != ShownWaiting)
	{
		Over = Toward(Over, To, DeltaSeconds / kLeverSeconds);
		ShownWaiting = Waiting;
		Door->Fit(1, yr::mesh::BuildHotelLever(*Inn, Eased(Over), Waiting));
	}
	// first the bolt and then the leaf; the other way about when it shuts, and never on someone standing in it
	const bool bInTheWay = FMath::Square(Cam.x - Inn->door.x) + FMath::Square(Cam.z - Inn->door.z) < 1.6 * 1.6;
	const double WasBolt = Bolt, WasOpen = DoorOpen;
	if (To > 0.0)
	{
		Bolt = Toward(Bolt, 1.0, DeltaSeconds / kBoltSeconds);
		if (Bolt >= 1.0) DoorOpen = Toward(DoorOpen, 1.0, DeltaSeconds / kLeafSeconds);
	}
	else if (DoorOpen > 0.0) { if (!bInTheWay) DoorOpen = Toward(DoorOpen, 0.0, DeltaSeconds / kLeafSeconds); }
	else Bolt = Toward(Bolt, 0.0, DeltaSeconds / kBoltSeconds);
	if (Bolt != WasBolt) Door->Fit(0, yr::mesh::BuildHotelBolt(*Inn, Eased(Bolt)));
	if (DoorOpen != WasOpen) Door->Swing(Eased(DoorOpen));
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

FVector2D UYRHotelLevel::LampSize(int32 Lamp) const { return Map->lamps[static_cast<size_t>(Lamp)].within ? Style.SourceCm : FVector2D(40.0, 40.0); } // a single bell, a cluster of them

FString UYRHotelLevel::AimHint(const FVector& Eye, const FVector& Look) const
{
	const int32 Thing = yr::hotel::AimedAt(*Inn, Core(Eye, YRConv::M), Core(Look, 1.0));
	if (Thing < 0) return FString();
	const bool bUntidy = Keeper.Untidy(Thing);
	if (Thing == yr::hotel::kLever) return FString(bUntidy ? TEXT("Left click / E: push the lever back") : TEXT("Left click / E: pull the lever"));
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
	return DoorOpen > 0.6 && yr::hotel::PastDoor(*Inn, X, Z);
}

FString UYRHotelLevel::DebugText() const
{
	return FString::Printf(TEXT("level3 seed %u | door (%.0f, %.0f) %s | its lever (%.0f, %.0f) | out of order %d, next in %.0f s\n"), Inn->seed,
		Inn->door.x * YRConv::M, Inn->door.z * YRConv::M, yr::hotel::DoorFree(Keeper) ? TEXT("open") : TEXT("bolted"), Inn->lever.x * YRConv::M, Inn->lever.z * YRConv::M,
		static_cast<int32>(Keeper.queue.size()), yr::hotel::kTidySeconds - Keeper.done) + Super::DebugText();
}
