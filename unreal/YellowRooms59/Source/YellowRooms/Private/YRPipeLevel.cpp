#include "YRPipeLevel.h"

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
#include "Mesh/YRPipeMesh.h"

DEFINE_LOG_CATEGORY_STATIC(LogYRPipes, Log, All);

namespace
{
	constexpr double kDoorSeconds = 1.9; // to swing open, in step with S_YRIronDoor
	/** A point or a direction of Unreal's in the core's frame (its height is y). */
	yr::pipes::V3 Core(const FVector& V, double Scale) { return {V.X / Scale, V.Z / Scale, V.Y / Scale}; }
}

// ---------------------------------------------------------------------------------------- the level

void UYRPipeLevel::Take(const FYRMapPtr& InMap)
{
	Super::Take(InMap);
	Pipes = &In(InMap);
	Map = &Pipes->map;
	Fuses.out.clear();
	const UYRSettings& Cfg = UYRSettings::Get();
	Style.Lumens = Cfg.PipeLumens;
	Style.RadiusCm = Cfg.PipeRadiusCm;
	Style.BounceFraction = Cfg.PipeBounceFraction;
	Style.MinUnshadowedCm = Cfg.PipeMinUnshadowedRadiusCm;
	Style.AmbientLux = Cfg.PipeAmbientLux;
	Style.RealGain = Cfg.PipeRealGain;
	Style.RealFill = Cfg.PipeRealFill;
	Style.SightM = 40.0;
	Style.HumVolume = 0.16f;
	Style.Cold = FLinearColor(0.90f, 1.f, 0.93f);
	Style.Warm = FLinearColor(1.f, 0.80f, 0.46f);
	Style.Floor = FLinearColor(1.f, 0.96f, 0.88f); // bare concrete
	Style.Ambient = FLinearColor(0.95f, 1.f, 0.90f);
}

bool UYRPipeLevel::Restore(const UYRSaveGame& From)
{
	Fuses.out.clear();
	if (From.MapPrint != static_cast<int64>(yr::pipes::Print(*Pipes))) return false;
	for (int32 K = 0; K < From.LampsOut.Num(); ++K)
	{
		const int32 Lamp = From.LampsOut[K];
		if (Lamp >= 0 && static_cast<size_t>(Lamp) < Map->lamps.size() && Map->lamps[static_cast<size_t>(Lamp)].within && !Fuses.Has(Lamp)) Fuses.Turn(Lamp);
	}
	return true;
}

void UYRPipeLevel::Save(UYRSaveGame& Into) const
{
	Into.MapPrint = static_cast<int64>(yr::pipes::Print(*Pipes));
	Into.LampsOut.Reset();
	for (int Lamp : Fuses.out) Into.LampsOut.Add(Lamp);
}

void UYRPipeLevel::Open(AYRLightRig* InRig, UYRMaterialLibrary* InLibrary, UAudioComponent* InHum, USoundAttenuation* InRange)
{
	Super::Open(InRig, InLibrary, InHum, InRange);
	FActorSpawnParameters P;
	P.Name = MakeUniqueObjectName(GetWorld()->PersistentLevel, AYRPlanDoor::StaticClass(), TEXT("YRIronDoor"));
	Door = GetWorld()->SpawnActor<AYRPlanDoor>(AYRPlanDoor::StaticClass(), FTransform::Identity, P);
	const bool bFree = yr::pipes::DoorFree(*Pipes, Fuses);
	DoorOpen = bFree ? 1.0 : 0.0;
	if (Door)
	{
		Door->Build(yr::mesh::BuildIronLeaf(*Pipes), Library);
		Door->Fit(0, yr::mesh::BuildIronFrame(*Pipes));
		Door->Wall(yr::mesh::BuildIronBlank(*Pipes));
		Door->Hide(!bFree);
		Door->Swing(DoorOpen);
	}
	const yr::plan::Lamp& Key = Map->lamps[static_cast<size_t>(Pipes->keyLamp)];
	UE_LOG(LogYRPipes, Log, TEXT("The iron door: at (%.0f, %.0f); it is there while the lamp at (%.0f, %.0f) is out, %.0f m along the wire"),
		Pipes->door.x * YRConv::M, Pipes->door.z * YRConv::M, Key.x * YRConv::M, Key.z * YRConv::M, Pipes->wireLength);
}

void UYRPipeLevel::Close()
{
	if (Door) Door->Destroy();
	Door = nullptr;
	Super::Close();
}

void UYRPipeLevel::Tick(APawn* Pawn, const yr::Camera2D& Cam, float DeltaSeconds)
{
	Super::Tick(Pawn, Cam, DeltaSeconds);
	const bool bFree = yr::pipes::DoorFree(*Pipes, Fuses);
	if (!Door || DoorOpen == (bFree ? 1.0 : 0.0)) return;
	// it does not shut on someone standing in it
	if (!bFree && FMath::Square(Cam.x - Pipes->door.x) + FMath::Square(Cam.z - Pipes->door.z) < 1.6 * 1.6) return;
	DoorOpen = FMath::Clamp(DoorOpen + (bFree ? DeltaSeconds : -DeltaSeconds) / kDoorSeconds, 0.0, 1.0);
	Door->Swing(DoorOpen * DoorOpen * (3.0 - 2.0 * DoorOpen));
	if (DoorOpen <= 0.0) Door->Hide(true); // the lamp burns again: it is wall
}

FVector UYRPipeLevel::StartLocation() const { return YRConv::ToUE(Pipes->start.x, Pipes->start.z, 0.0) + FVector(0, 0, 100); }
FRotator UYRPipeLevel::StartRotation() const { return FRotator(0.f, static_cast<float>(YRConv::YawToUE(Pipes->start.yaw)), 0.f); }

FYRChunkJob UYRPipeLevel::ChunkWork(int32 Chunk) const { return [Made = Held, Chunk, Out = Fuses]() { return yr::mesh::BuildPipeChunk(In(Made), Chunk, Out); }; }

float UYRPipeLevel::LampPower(int32 Lamp) const
{
	return yr::pipes::Live(*Pipes, Fuses, Lamp) ? FMath::Min(1.f, static_cast<float>(Map->lamps[static_cast<size_t>(Lamp)].power)) : 0.f;
}

int32 UYRPipeLevel::AimedLamp(const FVector& Eye, const FVector& Look) const { return yr::pipes::LampAimedAt(*Pipes, Core(Eye, YRConv::M), Core(Look, 1.0)); }

FString UYRPipeLevel::AimHint(const FVector& Eye, const FVector& Look) const
{
	const int32 Lamp = AimedLamp(Eye, Look);
	if (Lamp < 0) return FString();
	return FString(Fuses.Has(Lamp) ? TEXT("Left click / E: put the tube back") : TEXT("Left click / E: take the tube out"));
}

void UYRPipeLevel::Use(const FVector& Eye, const FVector& Look)
{
	const int32 Lamp = AimedLamp(Eye, Look);
	if (Lamp < 0) return;
	const bool bWasFree = yr::pipes::DoorFree(*Pipes, Fuses);
	Fuses.Turn(Lamp);
	PowerChanged();
	const yr::plan::Lamp& L = Map->lamps[static_cast<size_t>(Lamp)];
	StateChanged();
	Renew(Map->ChunkOf(L.shape)); // the tube is gone from its holder, or back in it
	if (Library->TubeTurn()) UGameplayStatics::PlaySoundAtLocation(this, Library->TubeTurn(), YRConv::ToUE(L.x, L.z, L.y), 0.7f, 1.f, 0.f, Range);
	const bool bFree = yr::pipes::DoorFree(*Pipes, Fuses);
	if (bFree == bWasFree || !Door) return;
	// in the dark beside one iron swings that was not there
	if (bFree) Door->Hide(false);
	if (bFree && Library->IronDoor()) UGameplayStatics::PlaySoundAtLocation(this, Library->IronDoor(), YRConv::ToUE(Pipes->door.x, Pipes->door.z, 1.1), 0.9f, 1.f, 0.f, Range);
}

bool UYRPipeLevel::IsWayOutOpen() const { return yr::pipes::DoorFree(*Pipes, Fuses); }

void UYRPipeLevel::Noises(const yr::Camera2D& Cam)
{
	// a drop on the floor, a knock along a pipe under the ceiling
	if (Time >= NextDrip)
	{
		NextDrip = Time + FMath::FRandRange(3.0, 12.0);
		Somewhere(Cam, 2.0, 14.0, 0.05, Library->Drip(), FMath::FRandRange(0.35f, 0.7f));
	}
	if (Time >= NextKnock)
	{
		NextKnock = Time + FMath::FRandRange(15.0, 60.0);
		Somewhere(Cam, 6.0, 20.0, 2.2, Library->Knock(), FMath::FRandRange(0.4f, 0.8f));
	}
}

bool UYRPipeLevel::IsPastWayOut(const FVector& Where) const
{
	double X, Z;
	YRConv::FromUE(Where, X, Z);
	return DoorOpen > 0.6 && yr::pipes::PastDoor(*Pipes, X, Z);
}

FString UYRPipeLevel::DebugText() const
{
	const yr::plan::Lamp& Key = Map->lamps[static_cast<size_t>(Pipes->keyLamp)];
	return FString::Printf(TEXT("level2 seed %u | door (%.0f, %.0f) %s | its lamp (%.0f, %.0f) | lamps out %d\n"), Pipes->seed,
		Pipes->door.x * YRConv::M, Pipes->door.z * YRConv::M, yr::pipes::DoorFree(*Pipes, Fuses) ? TEXT("there") : TEXT("only wall"), Key.x * YRConv::M, Key.z * YRConv::M, static_cast<int32>(Fuses.out.size()))
		+ Super::DebugText();
}
