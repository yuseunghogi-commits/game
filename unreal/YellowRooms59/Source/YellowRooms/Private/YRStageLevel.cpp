#include "YRStageLevel.h"

#include "YRAcoustics.h"
#include "Async/Async.h"
#include "Async/ParallelFor.h"
#include "Components/AudioComponent.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "YRCharacter.h"
#include "YRConvert.h"
#include "YRLightRig.h"
#include "YRMaterialLibrary.h"
#include "YRPlayerController.h"
#include "YRSaveGame.h"
#include "YRSettings.h"
#include "YRUpload.h"

#include <algorithm>

DEFINE_LOG_CATEGORY_STATIC(LogYRStage, Log, All);

namespace
{
	/** Parts nobody wants are kept this long (s): turning back does not make them again. */
	constexpr double kKeepSeconds = 5.0;
	/** A part this near (m) is waited for: better a hitch than a hole. */
	constexpr double kMustM = 1.5;
	double Ms(double Since) { return (FPlatformTime::Seconds() - Since) * 1000.0; }
	FVector ToUE(const yr::drift::V3& V, double Scale = YRConv::M) { return FVector(V.x * Scale, V.z * Scale, V.y * Scale); }
	FLinearColor Colour(const yr::drift::V3& V) { return FLinearColor(static_cast<float>(V.x), static_cast<float>(V.y), static_cast<float>(V.z), 1.f); }
	FRotator Turned(const yr::stage::View& V) { return FRotationMatrix::MakeFromXZ(ToUE(V.fore, 1.0), ToUE(V.up, 1.0)).Rotator(); }
	FString Sound(const char* Name) { return FString(TEXT("S_YR")) + UTF8_TO_TCHAR(Name); }
	void OnWorkers(int N, const std::function<void(int)>& Job) { ParallelFor(N, [&Job](int32 K) { Job(K); }); }
	void NearestFirst(std::vector<yr::stage::Want>& W) { std::sort(W.begin(), W.end(), [](const yr::stage::Want& A, const yr::stage::Want& B) { return A.gap < B.gap; }); }
}

// ---------------------------------------------------------------------------------------- what is seen

AYRStageParts::AYRStageParts()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	RootComponent = Root;
}

int32 AYRStageParts::Take()
{
	if (Free.Num() > 0)
	{
		const int32 Slot = Free.Pop();
		Meshes[Slot]->SetVisibility(true);
		return Slot;
	}
	UProceduralMeshComponent* M = NewObject<UProceduralMeshComponent>(this, FName(*FString::Printf(TEXT("Part%d"), Meshes.Num())));
	M->SetupAttachment(Root);
	M->SetMobility(EComponentMobility::Movable);
	M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M->SetCanEverAffectNavigation(false);
	M->SetCastShadow(false); // there is no light to cast one
	M->RegisterComponent();
	return Meshes.Add(M);
}

int32 AYRStageParts::LookOf(int32 Part, int32 Copy) const
{
	const FShown* S = Shown.Find(TPair<int32, int32>(Part, Copy));
	return S ? S->Look : -1;
}

void AYRStageParts::Show(int32 Part, int32 Copy, int32 Look, const FVector& At, const yr::mesh::Piece& Piece)
{
	FShown& S = Shown.FindOrAdd(TPair<int32, int32>(Part, Copy));
	if (S.Slot < 0) S.Slot = Take();
	S.Look = Look;
	YRUpload::ShowPiece(Meshes[S.Slot], Piece, Library);
	Meshes[S.Slot]->SetWorldLocation(At);
}

void AYRStageParts::Place(int32 Part, int32 Copy, const FVector& At, bool bAsleep, double Now)
{
	FShown* S = Shown.Find(TPair<int32, int32>(Part, Copy));
	if (!S) return;
	S->Wanted = Now;
	UProceduralMeshComponent* M = Meshes[S->Slot];
	if (!M->GetComponentLocation().Equals(At, 0.01)) M->SetWorldLocation(At);
	if (M->IsVisible() == bAsleep) M->SetVisibility(!bAsleep);
}

void AYRStageParts::Clear(double Now, double KeepSeconds)
{
	for (auto It = Shown.CreateIterator(); It; ++It)
	{
		UProceduralMeshComponent* M = Meshes[It.Value().Slot];
		if (It.Value().Wanted >= Now) continue;
		M->SetVisibility(false); // what is not wanted may not be seen: it may stand where something else is now
		if (Now - It.Value().Wanted < KeepSeconds) continue;
		M->ClearAllMeshSections();
		Free.Add(It.Value().Slot);
		It.RemoveCurrent();
	}
}

void AYRStageParts::Move(int32 Mover, int32 PieceNumber, const yr::mesh::Piece* Piece, const FTransform& Where, const FLinearColor& Light)
{
	if (!Movers.IsValidIndex(Mover))
	{
		if (!Piece && PieceNumber < 0) return;
		Movers.SetNum(Mover + 1);
	}
	FMover& M = Movers[Mover];
	if (PieceNumber < 0)
	{
		if (M.Slot >= 0) Meshes[M.Slot]->SetVisibility(false);
		return;
	}
	if (M.Slot < 0) M.Slot = Take();
	UProceduralMeshComponent* C = Meshes[M.Slot];
	TArray<int32>& Mine = PaintsOf.FindOrAdd(Mover);
	if (M.Piece != PieceNumber && Piece)
	{
		C->ClearAllMeshSections();
		int32 Used = 0;
		for (int32 S = 0; S < yr::mesh::kSurfaces; ++S)
		{
			const yr::mesh::Buffer& B = Piece->surf[static_cast<size_t>(S)];
			if (B.Empty()) continue;
			UMaterialInterface* Material = Library->Get(static_cast<yr::mesh::Surface>(S));
			if (UMaterialInstanceDynamic* Paint = Library->NewOwn(static_cast<yr::mesh::Surface>(S)))
			{
				if (Used == Mine.Num()) Mine.Add(Paints.Add(Paint));
				else { Library->DropOwn(Paints[Mine[Used]]); Paints[Mine[Used]] = Paint; }
				++Used;
				Material = Paint;
			}
			if (!Material) continue;
			YRUpload::FSection Sec;
			YRUpload::ToSection(B, Sec, true);
			YRUpload::ShowSection(C, S, Sec, Material);
		}
		M.Piece = PieceNumber;
		M.Light.R = -1.f;
	}
	if (!C->IsVisible()) C->SetVisibility(true);
	C->SetWorldTransform(Where);
	if (FMath::Abs(M.Light.R - Light.R) + FMath::Abs(M.Light.G - Light.G) + FMath::Abs(M.Light.B - Light.B) > 0.02f * (0.5f + Light.G))
	{
		M.Light = Light;
		for (int32 P : Mine) if (Paints[P]) Paints[P]->SetVectorParameterValue(TEXT("Here"), Light);
	}
}

// ---------------------------------------------------------------------------------------- the level

FYRMapPtr UYRStageLevel::LayOutAny(uint32 Seed, std::unique_ptr<yr::stage::Stage> (*Make)())
{
	const TSharedPtr<FYRStageMap, ESPMode::ThreadSafe> Made = MakeShared<FYRStageMap, ESPMode::ThreadSafe>();
	Made->Stage = std::shared_ptr<yr::stage::Stage>(Make());
	Made->Stage->each = OnWorkers;
	bool bBuilt = false;
	for (uint32 Try = 0; Try < 8 && !bBuilt; ++Try) bBuilt = Made->Stage->Build(Seed + Try * 7919u);
	if (!bBuilt) return nullptr;
	// what is seen first: some seconds of work, on every core there is, while the player is still in the level before
	std::vector<yr::stage::Want> First;
	Made->Stage->Wanted(First);
	NearestFirst(First);
	std::vector<FYRPartKey> Keys;
	for (const yr::stage::Want& W : First)
	{
		const FYRPartKey Key{W.part, Made->Stage->LookOf(W)};
		if (Made->Ready.count(Key)) continue;
		Made->Ready[Key] = nullptr;
		Keys.push_back(Key);
	}
	std::vector<FYRPiecePtr> Pieces(Keys.size());
	const yr::stage::Stage& Laid = *Made->Stage;
	OnWorkers(static_cast<int>(Keys.size()), [&](int K) { Pieces[static_cast<size_t>(K)] = std::make_shared<yr::mesh::Piece>(Laid.Part(Keys[static_cast<size_t>(K)].first, Keys[static_cast<size_t>(K)].second)); });
	for (size_t K = 0; K < Keys.size(); ++K) Made->Ready[Keys[K]] = Pieces[K];
	return Made;
}

void UYRStageLevel::Take(const FYRMapPtr& InMap)
{
	Super::Take(InMap);
	FYRStageMap& Made = In(InMap);
	Stage = Made.Stage;
	Stage->Restart(); // as it was laid out, whatever happened in it before
	const UYRSettings& Cfg = UYRSettings::Get();
	Stage->Pace(Cfg.WalkSpeed / YRConv::M, Cfg.RunSpeed / YRConv::M, Cfg.CrouchSpeed / YRConv::M);
	Ready = MoveTemp(Made.Ready);
	Made.Ready.clear();
	Asked.clear();
	Small.clear();
	Work = std::make_shared<FYRPartWork>();
	const yr::stage::Air Air = Stage->AirNow();
	Style.bOwnLight = true;
	Style.AmbientLux = 0.f;
	Style.ExposureEV100 = static_cast<float>(Air.exposure);
	Style.WhiteTemp = 6500.f;
	Style.RoomVolume = 0.f;
}

void UYRStageLevel::Pack(const yr::stage::Stage& Stage, UYRSaveGame& Into)
{
	Into.MapPrint = static_cast<int64>(Stage.Print());
	std::vector<double> Kept;
	Stage.Save(Kept);
	Into.Kept.Reset(static_cast<int32>(Kept.size()));
	for (double V : Kept) Into.Kept.Add(V);
}

bool UYRStageLevel::Unpack(const UYRSaveGame& From, yr::stage::Stage& Stage)
{
	if (From.MapPrint != static_cast<int64>(Stage.Print()) || From.Kept.Num() == 0) return false;
	std::vector<double> Kept;
	for (double V : From.Kept) Kept.push_back(V);
	return Stage.Load(Kept);
}

bool UYRStageLevel::Restore(const UYRSaveGame& From) { return Unpack(From, *Stage); }
void UYRStageLevel::Save(UYRSaveGame& Into) const { Pack(*Stage, Into); }

void UYRStageLevel::Open(AYRLightRig* InRig, UYRMaterialLibrary* InLibrary, UAudioComponent* InHum, USoundAttenuation* InRange)
{
	Rig = InRig;
	Library = InLibrary;
	Hum = InHum;
	Range = InRange;
	if (!Range)
	{
		Range = NewObject<USoundAttenuation>(this);
		YRAcoustics::Shape(*Range, 300.f, 3500.f, true); // nothing solid stands in these levels for a line of sight to find
	}
	if (Hum) Hum->SetVolumeMultiplier(0.001f); // the stage has its own
	// the flat stand-in materials need a light to be seen by
	if (Rig && !Library->IsComplete()) Rig->CreateAmbient(60.f, FLinearColor::White, true);
	FActorSpawnParameters P;
	P.Name = MakeUniqueObjectName(GetWorld()->PersistentLevel, AYRStageParts::StaticClass(), TEXT("YRStage"));
	Parts = GetWorld()->SpawnActor<AYRStageParts>(AYRStageParts::StaticClass(), FTransform::Identity, P);
	if (Parts) Parts->Begin(Library);
	UE_LOG(LogYRStage, Log, TEXT("%s: %d parts, %d ready"), UTF8_TO_TCHAR(Stage->Doing().c_str()), Stage->Parts(), static_cast<int32>(Ready.size()));
}

void UYRStageLevel::Close()
{
	for (auto& KV : Playing) if (KV.Value) KV.Value->Stop();
	Playing.Reset();
	if (Parts) Parts->Destroy();
	Parts = nullptr;
	Ready.clear();
	Asked.clear();
	Small.clear();
	Super::Close();
}

FYRPiecePtr UYRStageLevel::Fetch(const FYRPartKey& Key, bool bWait)
{
	const auto Found = Ready.find(Key);
	if (Found != Ready.end() && Found->second) return Found->second;
	if (bWait)
	{
		// it may be nearly done by a worker; making it here again costs no more than waiting would
		FYRPiecePtr Made = std::make_shared<yr::mesh::Piece>(Stage->Part(Key.first, Key.second));
		Ready[Key] = Made;
		return Made;
	}
	const int32 Most = FMath::Clamp(FPlatformMisc::NumberOfCores() - 2, 1, 6);
	{
		const std::lock_guard<std::mutex> Guard(Work->Lock);
		if (Asked.count(Key) || Work->Running >= Most) return nullptr;
		++Work->Running;
	}
	Asked[Key] = true;
	Async(EAsyncExecution::ThreadPool, [Laid = Stage, To = Work, Key]()
	{
		FYRPiecePtr Made = std::make_shared<yr::mesh::Piece>(Key.first < 0 ? Laid->PieceOf(-1 - Key.first) : Laid->Part(Key.first, Key.second));
		const std::lock_guard<std::mutex> Guard(To->Lock);
		To->Done[Key] = Made;
		--To->Running;
	});
	return nullptr;
}

void UYRStageLevel::Prepare(const FVector& Where, double WithinM)
{
	// everything in reach at once, on every core
	Stage->Wanted(Wants);
	std::vector<FYRPartKey> Keys;
	for (const yr::stage::Want& W : Wants)
	{
		const FYRPartKey Key{W.part, Stage->LookOf(W)};
		if (W.gap > FMath::Min(WithinM, 14.0) || (Ready.count(Key) && Ready[Key])) continue;
		if (std::find(Keys.begin(), Keys.end(), Key) == Keys.end()) Keys.push_back(Key);
	}
	std::vector<FYRPiecePtr> Made(Keys.size());
	OnWorkers(static_cast<int>(Keys.size()), [&](int K) { Made[static_cast<size_t>(K)] = std::make_shared<yr::mesh::Piece>(Stage->Part(Keys[static_cast<size_t>(K)].first, Keys[static_cast<size_t>(K)].second)); });
	for (size_t K = 0; K < Keys.size(); ++K) Ready[Keys[K]] = Made[K];
	// and all that can move, whether it does already or not; where there is too much of it, what may be wanted soon
	Soon.clear();
	Stage->Likely(Soon);
	for (int K = 0; K < Stage->Kept(); ++K) Soon.push_back(K);
	std::vector<FYRPiecePtr> Moving(Soon.size());
	OnWorkers(static_cast<int>(Soon.size()), [&](int K) { Moving[static_cast<size_t>(K)] = std::make_shared<yr::mesh::Piece>(Stage->PieceOf(Soon[static_cast<size_t>(K)])); });
	for (size_t K = 0; K < Soon.size(); ++K) Small[Soon[K]] = Moving[K];
	Follow(100000, 14.0);
	ShowMovers();
}

void UYRStageLevel::Follow(int32 Budget, double MustM)
{
	if (!Parts) return;
	const double T0 = FPlatformTime::Seconds();
	{
		const std::lock_guard<std::mutex> Guard(Work->Lock);
		for (auto& KV : Work->Done)
		{
			if (KV.first.first < 0) Small[-1 - KV.first.first] = KV.second;
			else Ready[KV.first] = KV.second;
			Asked.erase(KV.first);
		}
		Work->Done.clear();
	}
	Wants.clear();
	Stage->Wanted(Wants);
	NearestFirst(Wants);
	Missing = 0;
	std::map<FYRPartKey, bool> Still;
	for (const yr::stage::Want& W : Wants)
	{
		const int32 Look = Stage->LookOf(W);
		const FYRPartKey Key{W.part, Look};
		const FVector At = ToUE(W.shift);
		if (Parts->LookOf(W.part, W.copy) != Look)
		{
			const bool bMust = W.gap <= MustM && Parts->LookOf(W.part, W.copy) < 0;
			const FYRPiecePtr Piece = Budget > 0 || bMust ? Fetch(Key, bMust) : nullptr;
			if (Piece) { Parts->Show(W.part, W.copy, Look, At, *Piece); --Budget; ++Builds; }
			else { ++Missing; Still[Key] = true; }
		}
		Parts->Place(W.part, W.copy, At, W.asleep, Time);
	}
	Parts->Clear(Time, kKeepSeconds);
	// once it is up its numbers are no longer needed here
	for (auto It = Ready.begin(); It != Ready.end();) { if (Still.count(It->first)) ++It; else It = Ready.erase(It); }
	LastBuildMs = static_cast<float>(Ms(T0));
}

void UYRStageLevel::ShowMovers()
{
	if (!Parts) return;
	Soon.clear();
	Stage->Likely(Soon);
	for (int K : Soon) if (!Small.count(K)) Fetch(FYRPartKey(-1 - K, 0), false); // made by a worker, before it is needed
	for (int32 K = 0; K < Stage->Movers(); ++K)
	{
		const yr::stage::Moved M = Stage->MoverAt(K);
		if (M.piece >= 0) Soon.push_back(M.piece);
		const yr::mesh::Piece* Piece = nullptr;
		if (M.piece >= 0 && !Parts->Holds(K, M.piece))
		{
			FYRPiecePtr& Mine = Small[M.piece];
			if (!Mine) Mine = std::make_shared<yr::mesh::Piece>(Stage->PieceOf(M.piece));
			Piece = Mine.get();
		}
		// the core's axes x, y (up), z are Unreal's X, Z, Y
		const FTransform Where(FMatrix(ToUE(M.x, 1.0), ToUE(M.z, 1.0), ToUE(M.y, 1.0), ToUE(M.at)));
		Parts->Move(K, M.piece, Piece, Where, Colour(M.light));
	}
	// what is not likely to be wanted any more
	for (auto It = Small.begin(); It != Small.end();) { if (It->first < Stage->Kept() || std::find(Soon.begin(), Soon.end(), It->first) != Soon.end()) ++It; else It = Small.erase(It); }
}

void UYRStageLevel::PosePlayer(APawn* Pawn) const
{
	const yr::stage::View V = Stage->ViewNow();
	Pawn->SetActorLocation(ToUE(V.eye) - FVector(0, 0, Pawn->BaseEyeHeight), false, nullptr, ETeleportType::TeleportPhysics);
	if (AController* C = Pawn->GetController()) C->SetControlRotation(Turned(V));
}

void UYRStageLevel::Tick(APawn* Pawn, const yr::Camera2D& Cam, float DeltaSeconds)
{
	const double T0 = FPlatformTime::Seconds();
	const double Dt = FMath::Min(static_cast<double>(DeltaSeconds), 0.1);
	Time += Dt;
	AYRCharacter* Ch = Cast<AYRCharacter>(Pawn);
	Stage->Step(Ch ? Ch->TakeWish() : yr::stage::Wish(), Dt);
	PosePlayer(Pawn);
	Follow(2, kMustM);
	ShowMovers();
	const yr::stage::Air Air = Stage->AirNow();
	FLinearColor Over = Colour(Air.over);
	Over.A = Air.sky ? 1.f : 0.f;
	Library->SetAir(Colour(Air.mist), Air.per, Air.clear, Air.light, Over, Colour(Air.glare), FVector(Air.sunFrom.x, Air.sunFrom.z, Air.sunFrom.y));
	Listen(DeltaSeconds);
	if (!Stage->say.empty())
	{
		if (AYRPlayerController* PC = Cast<AYRPlayerController>(Pawn->GetController())) PC->Say(UTF8_TO_TCHAR(Stage->say.c_str()), 9.0);
		Stage->say.clear();
	}
	LastStreamingMs = static_cast<float>(Ms(T0));
}

void UYRStageLevel::Listen(float DeltaSeconds)
{
	for (const yr::stage::Cue& C : Stage->cues)
	{
		USoundBase* S = Library->Find(*Sound(C.name));
		if (!S) continue;
		if (C.here) UGameplayStatics::PlaySound2D(this, S, C.volume, C.pitch);
		else UGameplayStatics::PlaySoundAtLocation(this, S, ToUE(C.at), C.volume, C.pitch, 0.f, Range);
	}
	Stage->cues.clear();
	Loops.clear();
	Stage->Hear(Loops);
	for (const yr::stage::Loop& L : Loops)
	{
		const FString Name = Sound(L.name);
		TObjectPtr<UAudioComponent>& C = Playing.FindOrAdd(Name);
		if (!C)
		{
			USoundBase* S = L.volume > 0.f ? Library->Find(*Name) : nullptr;
			if (!S) continue;
			C = L.here ? UGameplayStatics::CreateSound2D(this, S, 1.f, 1.f, 0.f, nullptr, true, false) : UGameplayStatics::SpawnSoundAtLocation(this, S, ToUE(L.at), FRotator::ZeroRotator, 1.f, 1.f, 0.f, Range, nullptr, false);
			if (!C) continue;
			C->SetVolumeMultiplier(0.001f);
			C->Play();
		}
		const float To = FMath::Max(0.001f, L.volume); // at nought it would stop
		C->SetVolumeMultiplier(C->VolumeMultiplier + (To - C->VolumeMultiplier) * FMath::Min(1.f, DeltaSeconds * 6.f));
		C->SetPitchMultiplier(L.pitch);
		if (!L.here) C->SetWorldLocation(ToUE(L.at));
	}
}

FVector UYRStageLevel::StartLocation() const { return ToUE(Stage->ViewNow().eye); }
FRotator UYRStageLevel::StartRotation() const { return Turned(Stage->ViewNow()); }

FString UYRStageLevel::AimHint(const FVector& Eye, const FVector& Look) const
{
	const std::string What = Stage->Hint();
	return What.empty() ? FString() : FString(TEXT("Left click / E: ")) + UTF8_TO_TCHAR(What.c_str());
}

void UYRStageLevel::Use(const FVector& Eye, const FVector& Look) { Stage->Use(); }
bool UYRStageLevel::IsWayOutOpen() const { return Stage->WayOutOpen(); }
bool UYRStageLevel::IsPastWayOut(const FVector& Where) const { return Stage->PastWayOut(); }

FString UYRStageLevel::DebugText() const
{
	const yr::drift::V3 E = Stage->ViewNow().eye;
	return FString::Printf(TEXT("%s | at (%.1f, %.1f, %.1f) m\nparts up %d, to come %d | %.2f ms a frame, of it showing %.2f ms"), UTF8_TO_TCHAR(Stage->Doing().c_str()), E.x, E.z, E.y,
		Parts ? Parts->NumShown() : 0, Missing, LastStreamingMs, LastBuildMs);
}
