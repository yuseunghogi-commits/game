#include "YRDriftLevel.h"

#include "Async/ParallelFor.h"
#include "Components/AudioComponent.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "Sound/SoundBase.h"
#include "YRCharacter.h"
#include "YRConvert.h"
#include "YRLightRig.h"
#include "YRMaterialLibrary.h"
#include "YRPlayerController.h"
#include "YRSaveGame.h"
#include "YRSettings.h"
#include "YRUpload.h"
#include "Core/YRDriftLight.h"

DEFINE_LOG_CATEGORY_STATIC(LogYRDrift, Log, All);

namespace
{
	/** Past this there is next to nothing left of a cell in the mist (m, to its middle); the ball of mist lies behind it. */
	constexpr double kCellSeenM = 260.0, kSkyM = 330.0;
	constexpr double kSheetsM = 60.0;
	constexpr int32 kStanceNumbers = 6;
	double Ms(double Since) { return (FPlatformTime::Seconds() - Since) * 1000.0; }
	FVector ToUE(const yr::drift::V3& V, double Scale = YRConv::M) { return FVector(V.x * Scale, V.z * Scale, V.y * Scale); }
}

// ---------------------------------------------------------------------------------------- what is seen

AYRDriftBlocks::AYRDriftBlocks()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	RootComponent = Root;
}

UProceduralMeshComponent* AYRDriftBlocks::NewMesh(const TCHAR* Name)
{
	UProceduralMeshComponent* M = NewObject<UProceduralMeshComponent>(this, FName(Name));
	M->SetupAttachment(Root);
	M->SetMobility(EComponentMobility::Movable);
	M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M->SetCanEverAffectNavigation(false);
	M->SetCastShadow(false); // there is no light to cast one
	M->RegisterComponent();
	return M;
}

void AYRDriftBlocks::Begin(int32 NumCells, int32 NumPictures, const UYRMaterialLibrary* InLibrary)
{
	Library = InLibrary;
	Cells.SetNum(NumCells);
	Pictures.SetNum(NumPictures);
	if (!Library || !Library->Mist()) return;
	Sky = NewMesh(TEXT("Mist"));
	YRUpload::FSection Sec;
	YRUpload::ToSection(yr::mesh::BuildDriftSky(), Sec);
	YRUpload::ShowSection(Sky, 0, Sec, Library->Mist());
	Sky->SetRelativeScale3D(FVector(kSkyM));
}

void AYRDriftBlocks::ShowCell(int32 Cell, const yr::mesh::Piece& Piece)
{
	if (!Cells.IsValidIndex(Cell)) return;
	if (!Cells[Cell])
	{
		Cells[Cell] = NewMesh(*FString::Printf(TEXT("Cell%d"), Cell));
		Cells[Cell]->SetCullDistance(static_cast<float>(kCellSeenM * YRConv::M));
	}
	YRUpload::ShowPiece(Cells[Cell], Piece, Library);
}

void AYRDriftBlocks::ShowPicture(int32 Picture, const yr::mesh::Piece& Piece)
{
	if (!Pictures.IsValidIndex(Picture)) return;
	if (!Pictures[Picture]) Pictures[Picture] = NewMesh(*FString::Printf(TEXT("Picture%d"), Picture));
	YRUpload::ShowPiece(Pictures[Picture], Piece, Library);
}

void AYRDriftBlocks::ShowSheets(const yr::mesh::Buffer& B)
{
	UMaterialInterface* Material = Library ? Library->Get(yr::mesh::Surface::Paper) : nullptr;
	if (B.Empty() || !Material) { if (Sheets) Sheets->ClearMeshSection(0); return; }
	if (!Sheets) Sheets = NewMesh(TEXT("Sheets"));
	YRUpload::FSection Sec;
	YRUpload::ToSection(B, Sec, true);
	YRUpload::ShowSection(Sheets, 0, Sec, Material);
}

void AYRDriftBlocks::MoveSky(const FVector& Eye) { if (Sky) Sky->SetWorldLocation(Eye); }

int32 AYRDriftBlocks::NumShown() const
{
	int32 N = 0;
	for (const UProceduralMeshComponent* C : Cells) N += C != nullptr;
	return N;
}

// ---------------------------------------------------------------------------------------- the level

FYRMapPtr UYRDriftLevel::LayOut(uint32 Seed)
{
	const TSharedPtr<FYRDriftMap, ESPMode::ThreadSafe> Made = MakeShared<FYRDriftMap, ESPMode::ThreadSafe>();
	for (uint32 Try = 0; Try < 8; ++Try)
	{
		if (!yr::drift::Build(Made->Level, Seed + Try * 7919u)) continue;
		// Some seconds of work, on every core there is. The player is still in the level before when it is asked for.
		const auto Each = [](int N, const std::function<void(int)>& Job) { ParallelFor(N, [&Job](int32 K) { Job(K); }); };
		yr::drift::BakeLight(Made->Level, Each);
		Made->Cells = yr::mesh::CellsOf(Made->Level);
		Made->Built.resize(static_cast<size_t>(Made->Cells.Count()));
		Each(Made->Cells.Count(), [&Made](int K) { Made->Built[static_cast<size_t>(K)] = yr::mesh::BuildDriftCell(Made->Level, Made->Cells, K); });
		return Made;
	}
	return nullptr;
}

void UYRDriftLevel::Take(const FYRMapPtr& InMap)
{
	Super::Take(InMap);
	Drift = &In(InMap);
	for (yr::drift::Picture& P : Drift->Level.pictures) P.set = 0; // as it was laid out, whatever happened in it before
	Walker = yr::drift::Walker();
	Walker.Put(Drift->Level.start);
	Gaze = yr::drift::Gaze();
	ShownSet.assign(Drift->Level.pictures.size(), -1.0);
	const UYRSettings& Cfg = UYRSettings::Get();
	Walker.walkSpeed = Cfg.WalkSpeed / YRConv::M;
	Walker.runSpeed = Cfg.RunSpeed / YRConv::M;
	Walker.carefulSpeed = Cfg.CrouchSpeed / YRConv::M;
	Style.bOwnLight = true;
	Style.AmbientLux = 0.f;
	Style.ExposureEV100 = 5.6f; // its light is that of an overcast day through a thick curtain
	Style.HumVolume = 0.22f;
	Style.RoomVolume = 0.75f;
	Style.WhiteTemp = 6500.f;
	Clear = 0;
	bTold = false;
}

void UYRDriftLevel::Pack(const yr::drift::Map& Level, const yr::drift::Walker& Walker, UYRSaveGame& Into)
{
	Into.MapPrint = static_cast<int64>(yr::drift::PrintOf(Level));
	const yr::drift::Pose3 P = Walker.Where();
	Into.Stance = {P.feet.x, P.feet.y, P.feet.z, static_cast<double>(P.down), P.yaw, Walker.lift};
	Into.Pictures.Reset();
	for (const yr::drift::Picture& One : Level.pictures) Into.Pictures.Add(One.set);
}

bool UYRDriftLevel::Unpack(const UYRSaveGame& From, yr::drift::Map& Level, yr::drift::Walker& Walker)
{
	if (From.MapPrint != static_cast<int64>(yr::drift::PrintOf(Level)) || From.Stance.Num() != kStanceNumbers || From.Pictures.Num() != static_cast<int32>(Level.pictures.size())) return false;
	yr::drift::Pose3 P;
	P.feet = {From.Stance[0], From.Stance[1], From.Stance[2]};
	P.down = FMath::Clamp(static_cast<int32>(From.Stance[3]), 0, yr::drift::kDirs - 1);
	P.yaw = From.Stance[4];
	Walker.Put(P); // in the air it finds that out by itself in the first step
	Walker.lift = From.Stance[5];
	for (size_t K = 0; K < Level.pictures.size(); ++K) Level.pictures[K].set = From.Pictures[static_cast<int32>(K)] > 0.0 ? 1.0 : 0.0; // one that had begun is whole
	return true;
}

bool UYRDriftLevel::Restore(const UYRSaveGame& From) { return Unpack(From, Drift->Level, Walker); }
void UYRDriftLevel::Save(UYRSaveGame& Into) const { Pack(Drift->Level, Walker, Into); }

void UYRDriftLevel::Open(AYRLightRig* InRig, UYRMaterialLibrary* InLibrary, UAudioComponent* InHum, USoundAttenuation* InRange)
{
	Rig = InRig;
	Library = InLibrary;
	Hum = InHum;
	Range = InRange;
	if (Hum) Hum->SetVolumeMultiplier(0.001f); // at nought it would stop
	// the flat stand-in materials need a light to be seen by
	if (Rig && !Library->IsComplete()) Rig->CreateAmbient(60.f, FLinearColor(0.75f, 0.9f, 1.f), true);
	FActorSpawnParameters P;
	P.Name = MakeUniqueObjectName(GetWorld()->PersistentLevel, AYRDriftBlocks::StaticClass(), TEXT("YRDrift"));
	Blocks = GetWorld()->SpawnActor<AYRDriftBlocks>(AYRDriftBlocks::StaticClass(), FTransform::Identity, P);
	if (Blocks) Blocks->Begin(Drift->Cells.Count(), static_cast<int32>(Drift->Level.pictures.size()), Library);
	const yr::drift::Picture& Out = Drift->Level.WayOut();
	UE_LOG(LogYRDrift, Log, TEXT("The way out is whole from (%.0f, %.0f, %.0f), down is %d there; %d blocks, %d rooms, light at %d places"),
		Out.eye.o.x * YRConv::M, Out.eye.o.z * YRConv::M, Out.eye.o.y * YRConv::M, yr::drift::Opposite(Out.eye.y), static_cast<int32>(Drift->Level.blocks.size()),
		static_cast<int32>(Drift->Level.rooms.size()), static_cast<int32>(Drift->Level.light.size()));
}

void UYRDriftLevel::Close()
{
	if (Blocks) Blocks->Destroy();
	Blocks = nullptr;
	Super::Close();
}

void UYRDriftLevel::Prepare(const FVector& Where, double WithinM) { Upload(0, FMath::Max(WithinM, 60.0)); }

void UYRDriftLevel::Upload(int32 Budget, double MustM)
{
	if (!Blocks) return;
	const double T0 = FPlatformTime::Seconds();
	const yr::drift::V3 Eye = Walker.Eye();
	TArray<TPair<double, int32>> Missing;
	for (int32 K = 0; K < Drift->Cells.Count(); ++K)
		if (!Blocks->Has(K)) Missing.Add(TPair<double, int32>(Drift->Cells.Gap(K, Eye), K));
	if (Missing.Num() == 0) return;
	Missing.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key; });
	for (int32 K = 0; K < Missing.Num() && (K < Budget || Missing[K].Key <= MustM); ++K)
	{
		Blocks->ShowCell(Missing[K].Value, Drift->Built[static_cast<size_t>(Missing[K].Value)]);
		++Builds;
	}
	LastBuildMs = static_cast<float>(Ms(T0));
}

void UYRDriftLevel::PosePlayer(APawn* Pawn) const
{
	Pawn->SetActorLocation(ToUE(Walker.Eye()) - FVector(0, 0, Pawn->BaseEyeHeight), false, nullptr, ETeleportType::TeleportPhysics);
	if (AController* C = Pawn->GetController())
		C->SetControlRotation(FRotationMatrix::MakeFromXZ(ToUE(Walker.Forward(), 1.0), ToUE(Walker.Up(), 1.0)).Rotator());
}

void UYRDriftLevel::Tick(APawn* Pawn, const yr::Camera2D& Cam, float DeltaSeconds)
{
	const double T0 = FPlatformTime::Seconds();
	const double Dt = FMath::Min(static_cast<double>(DeltaSeconds), 0.1);
	Time += Dt;
	yr::drift::Map& Level = Drift->Level;
	AYRCharacter* Ch = Cast<AYRCharacter>(Pawn);
	Walker.Step(Level, Ch ? Ch->TakeWish() : yr::drift::Wish(), Dt);
	Gaze.Step(Level, Walker, Dt);
	PosePlayer(Pawn);

	const auto Play = [&](const TCHAR* Name, float Volume, float Pitch) { if (USoundBase* S = Library->Find(Name)) UGameplayStatics::PlaySound2D(this, S, Volume, Pitch); };
	if (Walker.leapt) Play(TEXT("S_YRDriftLeap"), 0.55f, FMath::FRandRange(0.94f, 1.06f));
	if (Walker.landed) Play(TEXT("S_YRDriftLand"), FMath::Clamp(static_cast<float>(Walker.landing) / 6.f, 0.12f, 0.8f), FMath::FRandRange(0.92f, 1.08f));
	if (Gaze.set >= 0) Play(TEXT("S_YRDriftWhole"), 0.9f, 1.f);

	if (!bTold && Time > 1.0)
	{
		bTold = true;
		if (AYRPlayerController* PC = Cast<AYRPlayerController>(Pawn->GetController()))
			PC->Say(TEXT("Space: hop     hold Space, look, let go: leap     C: tread carefully"), 9.0);
	}

	Upload(2, 0.0);
	const FVector Eye = ToUE(Walker.Eye());
	if (Blocks)
	{
		for (size_t K = 0; K < Level.pictures.size(); ++K)
			if (Level.pictures[K].set != ShownSet[K])
			{
				ShownSet[K] = Level.pictures[K].set;
				Blocks->ShowPicture(static_cast<int32>(K), yr::mesh::BuildDriftPicture(Level, static_cast<int>(K)));
			}
		Blocks->ShowSheets(yr::mesh::BuildDriftSheets(Level, Walker.Eye(), kSheetsM, Time));
		Blocks->MoveSky(Eye);
	}
	// with walls all round, the mist only begins some way off
	ShutTimer -= Dt;
	if (ShutTimer <= 0) { ShutTimer = 0.2; Shut = Level.Shut(Walker.Eye()); }
	const double Want = yr::drift::kClearIndoors * FMath::Clamp((Shut - 0.55) / 0.4, 0.0, 1.0);
	Clear += (Want - Clear) * FMath::Min(1.0, Dt * 2.0);
	Library->SetMist(Walker.Eye().y, Clear);
	Listen(DeltaSeconds);
	LastStreamingMs = static_cast<float>(Ms(T0));
}

void UYRDriftLevel::Listen(float DeltaSeconds)
{
	if (!Hum) return;
	// the lamps of the yellow rooms, close by
	double Near = 0;
	const yr::drift::V3 Eye = Walker.Eye();
	for (const yr::drift::Lamp& L : Drift->Level.lamps)
		if (L.lumens > 0) { const double Away = Length(L.at - Eye); if (Away < 8.0) Near += 1.0 - Away / 8.0; }
	const float To = static_cast<float>(FMath::Clamp(Near / 2.0, 0.0, 1.0)) * Style.HumVolume;
	Humming += (To - Humming) * FMath::Min(1.f, DeltaSeconds * 3.f);
	Hum->SetVolumeMultiplier(FMath::Max(0.001f, Humming));
}

FVector UYRDriftLevel::StartLocation() const { return ToUE(Walker.Eye()); }
FRotator UYRDriftLevel::StartRotation() const { return FRotationMatrix::MakeFromXZ(ToUE(Walker.Forward(), 1.0), ToUE(Walker.Up(), 1.0)).Rotator(); }

bool UYRDriftLevel::IsPastWayOut(const FVector& Where) const
{
	const yr::drift::Picture& Out = Drift->Level.WayOut();
	return Out.set >= 1.0 && yr::drift::IsPast(Out, Walker.Eye());
}

FString UYRDriftLevel::DebugText() const
{
	static const TCHAR* const Doing[] = {TEXT("standing"), TEXT("falling"), TEXT("leaping"), TEXT("adrift")};
	const yr::drift::Picture& Out = Drift->Level.WayOut();
	const yr::drift::V3 E = Walker.Eye();
	return FString::Printf(TEXT("level0.5 seed %u | at (%.1f, %.1f, %.1f) m, %s, down %d | the way out is whole from (%.1f, %.1f, %.1f), down %d; %.1f m off, set %.2f\ncells %d of %d | mist from %.1f m | %.2f ms a frame, last upload %.2f ms"),
		Drift->Level.seed, E.x, E.z, E.y, Doing[static_cast<int32>(Walker.mode)], Walker.down, Out.eye.o.x, Out.eye.o.z, Out.eye.o.y, yr::drift::Opposite(Out.eye.y), Length(Out.eye.o - E), Out.set,
		Blocks ? Blocks->NumShown() : 0, Drift->Cells.Count(), Clear, LastStreamingMs, LastBuildMs);
}
