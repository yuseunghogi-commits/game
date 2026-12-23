#include "YRPipeLevel.h"

#include "Components/AudioComponent.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "ProceduralMeshComponent.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "YRCollisionSet.h"
#include "YRConvert.h"
#include "YRMaterialLibrary.h"
#include "YRSaveGame.h"
#include "YRSettings.h"
#include "YRUpload.h"
#include "Mesh/YRPipeMesh.h"

DEFINE_LOG_CATEGORY_STATIC(LogYRPipes, Log, All);

namespace
{
	constexpr double kDoorSeconds = 1.9; // to swing open, in step with S_YRIronDoor
	/** A point or a direction of Unreal's in the core's frame (its height is y). */
	yr::pipes::V3 Core(const FVector& V, double Scale) { return {V.X / Scale, V.Z / Scale, V.Y / Scale}; }
}

// ---------------------------------------------------------------------------------------- the door

AYRIronDoor::AYRIronDoor()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	RootComponent = Root;
	Leaf = YRUpload::MakeMesh(this, TEXT("Leaf"), Root);
	Lock = YRUpload::MakeMesh(this, TEXT("Lock"), Root);
	LeafCollision = YRUpload::MakeCollision(this, TEXT("LeafCollision"), Root);
	Magnet = CreateDefaultSubobject<UAudioComponent>(TEXT("Magnet"));
	Magnet->SetupAttachment(Root);
	Magnet->bAutoActivate = false;
}

void AYRIronDoor::Build(const yr::pipes::Level& Level, const UYRMaterialLibrary* InLibrary)
{
	Library = InLibrary;
	const yr::mesh::IronLeaf Built = yr::mesh::BuildIronLeaf(Level);
	YRUpload::ShowPiece(Leaf, Built.piece, Library);
	Leaf->SetRelativeLocation(YRConv::ToUE(Built.x, Built.z));
	Turn = Built.swing * yr::mesh::kExitSwingDeg; // from +x towards +z is from X towards Y: a positive yaw
	LeafCollision->SetTurnedBoxes({Built.shut});
	Close = NewObject<USoundAttenuation>(this);
	Close->Attenuation.FalloffDistance = 550.f; // heard at the door, not down the tunnel
	Magnet->SetRelativeLocation(YRConv::ToUE(Level.door.x, Level.door.z, Level.door.h));
	Magnet->AttenuationSettings = Close;
	if (Library && Library->MagnetLoop()) Magnet->SetSound(Library->MagnetLoop());
}

void AYRIronDoor::SetHeld(const yr::pipes::Level& Level, bool bHeld)
{
	YRUpload::ShowPiece(Lock, yr::mesh::BuildIronLock(Level, bHeld), Library);
	if (bHeld && Library && Library->MagnetLoop()) Magnet->Play();
	else Magnet->Stop();
}

void AYRIronDoor::Swing(double Open)
{
	Leaf->SetRelativeRotation(FRotator(0.0, Turn * Open, 0.0));
	LeafCollision->SetSolid(Open < 0.7);
}

// ---------------------------------------------------------------------------------------- the level

FYRPipeMap UYRPipeLevel::LayOut(uint32 Seed)
{
	FYRPipeMap Made = MakeShared<yr::pipes::Level, ESPMode::ThreadSafe>();
	// a seed without a valid layout has never been met; the next ones follow from it, so a save finds the same map
	for (uint32 Try = 0; Try < 8; ++Try)
		if (yr::pipes::Build(*Made, Seed + Try * 7919u)) return Made;
	return nullptr;
}

void UYRPipeLevel::Take(const FYRPipeMap& InMap)
{
	Pipes = InMap;
	Map = &Pipes->map;
	Fuses.out.clear();
	const UYRSettings& Cfg = UYRSettings::Get();
	Style.Lumens = Cfg.PipeLumens;
	Style.RadiusCm = Cfg.PipeRadiusCm;
	Style.BounceFraction = Cfg.PipeBounceFraction;
	Style.MinUnshadowedCm = Cfg.PipeMinUnshadowedRadiusCm;
	Style.SightM = 40.0;
	Style.HumVolume = 0.16f;
	Style.Cold = FLinearColor(0.90f, 1.f, 0.93f);
	Style.Warm = FLinearColor(1.f, 0.80f, 0.46f);
	Style.Floor = FLinearColor(1.f, 0.96f, 0.88f); // bare concrete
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
	P.Name = MakeUniqueObjectName(GetWorld()->PersistentLevel, AYRIronDoor::StaticClass(), TEXT("YRIronDoor"));
	Door = GetWorld()->SpawnActor<AYRIronDoor>(AYRIronDoor::StaticClass(), FTransform::Identity, P);
	const bool bFree = yr::pipes::DoorFree(*Pipes, Fuses);
	DoorOpen = bFree ? 1.0 : 0.0;
	if (Door)
	{
		Door->Build(*Pipes, Library);
		Door->SetHeld(*Pipes, !bFree);
		Door->Swing(DoorOpen);
	}
	const yr::plan::Lamp& Key = Map->lamps[static_cast<size_t>(Pipes->keyLamp)];
	UE_LOG(LogYRPipes, Log, TEXT("The iron door: at (%.0f, %.0f); its lock hangs on the lamp at (%.0f, %.0f), %.0f m of wire away"),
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
}

FVector UYRPipeLevel::StartLocation() const { return YRConv::ToUE(Pipes->start.x, Pipes->start.z, 0.0) + FVector(0, 0, 100); }
FRotator UYRPipeLevel::StartRotation() const { return FRotator(0.f, static_cast<float>(YRConv::YawToUE(Pipes->start.yaw)), 0.f); }

yr::mesh::ChunkBuild UYRPipeLevel::BuildChunk(int32 Chunk) const { return yr::mesh::BuildPipeChunk(*Pipes, Chunk, Fuses); }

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
	Rebuild(Map->ChunkOf(L.shape)); // the tube is gone from its holder, or back in it
	if (Library->TubeTurn()) UGameplayStatics::PlaySoundAtLocation(this, Library->TubeTurn(), YRConv::ToUE(L.x, L.z, L.y), 0.7f, 1.f, 0.f, Range);
	const bool bFree = yr::pipes::DoorFree(*Pipes, Fuses);
	if (bFree == bWasFree || !Door) return;
	Door->SetHeld(*Pipes, !bFree);
	// far away iron swings; down here only a trace of it arrives
	if (bFree && Library->IronDoor()) UGameplayStatics::PlaySound2D(this, Library->IronDoor(), 0.16f, 0.8f);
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
		Pipes->door.x * YRConv::M, Pipes->door.z * YRConv::M, yr::pipes::DoorFree(*Pipes, Fuses) ? TEXT("open") : TEXT("held"), Key.x * YRConv::M, Key.z * YRConv::M, static_cast<int32>(Fuses.out.size()))
		+ Super::DebugText();
}
