#include "YRPlanLevel.h"

#include <mutex>

#include "Async/Async.h"
#include "Async/ParallelFor.h"
#include "Components/AudioComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "ProceduralMeshComponent.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "YRCollisionSet.h"
#include "YRConvert.h"
#include "YRCourtLevel.h"
#include "YRDriftLevel.h"
#include "YRHotelLevel.h"
#include "YRLightRig.h"
#include "YRMallLevel.h"
#include "YRMaterialLibrary.h"
#include "YRPipeLevel.h"
#include "YRPoolsLevel.h"
#include "YRSchoolLevel.h"
#include "YRSettings.h"
#include "YRStageLevel.h"
#include "YRSuburbLevel.h"
#include "YRUpload.h"
#include "Core/YRLighting.h"
#include "Core/YRTube.h"
#include "Mesh/YRMetroMesh.h"
#include "Mesh/YRMuseumMesh.h"
#include "Mesh/YRPortMesh.h"
#include "Mesh/YRSeaMesh.h"
#include "Mesh/YRStairsMesh.h"

namespace
{
	/** Chunks this near (m) are kept built whether or not they can be seen, so walls are solid well before they are reached. */
	constexpr double kNearM = 14.0;
	/** A chunk out of reach and out of sight is kept this long (s): turning back does not build it again. */
	constexpr double kKeepSeconds = 6.0;
	double Ms(double Since) { return (FPlatformTime::Seconds() - Since) * 1000.0; }
	double GapTo(const yr::plan::Chunk& C, yr::plan::P2 Q)
	{
		const double Dx = FMath::Max(0.0, FMath::Max(C.x0 - Q.x, Q.x - C.x1)), Dz = FMath::Max(0.0, FMath::Max(C.z0 - Q.z, Q.z - C.z1));
		return FMath::Sqrt(Dx * Dx + Dz * Dz);
	}
}

/** A chunk built and turned into the engine's arrays: all of it that any thread may do. */
struct FYRChunkReady
{
	yr::mesh::ChunkBuild Built; // of its surfaces only the lamps' glass is kept
	YRUpload::FSection Sections[yr::mesh::kSurfaces];

	FYRChunkReady(yr::mesh::ChunkBuild In, bool bFlip) : Built(MoveTemp(In))
	{
		for (int32 S = 0; S < yr::mesh::kSurfaces; ++S)
		{
			yr::mesh::Buffer& B = Built.main.surf[static_cast<size_t>(S)];
			if (B.Empty()) continue;
			YRUpload::ToSection(B, Sections[S], false, bFlip);
			if (S != static_cast<int32>(Built.lens[0]) && S != static_cast<int32>(Built.lens[1])) B = yr::mesh::Buffer();
		}
	}
};
using FYRChunkReadyPtr = std::shared_ptr<const FYRChunkReady>;

struct FYRChunkWork
{
	std::mutex Lock;
	std::map<int32, std::pair<int32, FYRChunkReadyPtr>> Done; // by chunk: as the level was in which edition, and what was made
	int32 Running = 0;
};

const TArray<FYRPlanKind>& YRPlanKinds()
{
	static const TArray<FYRPlanKind> Kinds = {
		{TEXT("level2"), TEXT("Level 2"), yr::Layout::Pipes, &UYRPipeLevel::StaticClass, &UYRPipeLevel::LayOut},
		{TEXT("level3"), TEXT("Level 3"), yr::Layout::Inn, &UYRHotelLevel::StaticClass, &UYRHotelLevel::LayOut},
		{TEXT("level4"), TEXT("Level 4"), yr::Layout::School, &UYRSchoolLevel::StaticClass, &UYRSchoolLevel::LayOut},
		{TEXT("level5"), TEXT("Level 5"), yr::Layout::Mall, &UYRMallLevel::StaticClass, &UYRMallLevel::LayOut},
		{TEXT("level6"), TEXT("Level 6"), yr::Layout::Suburb, &UYRSuburbLevel::StaticClass, &UYRSuburbLevel::LayOut},
		{TEXT("level7"), TEXT("Level 7"), yr::Layout::Pools, &UYRPoolsLevel::StaticClass, &UYRPoolsLevel::LayOut},
		{TEXT("level8"), TEXT("Level 8"), yr::Layout::Stairs, &UYRStageLevel::StaticClass, &UYRStageLevel::LayOut<&yr::stage::MakeStairs>},
		{TEXT("level9"), TEXT("Level 9"), yr::Layout::Sea, &UYRStageLevel::StaticClass, &UYRStageLevel::LayOut<&yr::stage::MakeSea>},
		{TEXT("level10"), TEXT("Level 10"), yr::Layout::Metro, &UYRStageLevel::StaticClass, &UYRStageLevel::LayOut<&yr::stage::MakeMetro>},
		{TEXT("level11"), TEXT("Level 11"), yr::Layout::Port, &UYRStageLevel::StaticClass, &UYRStageLevel::LayOut<&yr::stage::MakePort>},
		{TEXT("level12"), TEXT("Level 12"), yr::Layout::Museum, &UYRStageLevel::StaticClass, &UYRStageLevel::LayOut<&yr::stage::MakeMuseum>},
		{TEXT("level13"), TEXT("Level 13"), yr::Layout::Court, &UYRCourtLevel::StaticClass, &UYRCourtLevel::LayOut},
		{TEXT("level0.5"), TEXT("Level 0.5"), yr::Layout::Drift, &UYRDriftLevel::StaticClass, &UYRDriftLevel::LayOut},
	};
	return Kinds;
}

// ---------------------------------------------------------------------------------------- one chunk

AYRPlanChunk::AYRPlanChunk()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	RootComponent = Root;
	Surfaces = YRUpload::MakeMesh(this, TEXT("Surfaces"), Root);
	Collision = YRUpload::MakeCollision(this, TEXT("Collision"), Root);
}

int32 AYRPlanChunk::NumCollisionBoxes() const { return Collision->NumBoxes(); }

int32 AYRPlanChunk::NumOwnedComponents() const
{
	TInlineComponentArray<UActorComponent*> Comps(this);
	return Comps.Num();
}

void AYRPlanChunk::Show(yr::mesh::ChunkBuild Built, const UYRMaterialLibrary* Library) { Show(FYRChunkReady(MoveTemp(Built), UYRSettings::Get().bFlipWinding), Library); }

void AYRPlanChunk::Show(const FYRChunkReady& Made, const UYRMaterialLibrary* Library)
{
	const yr::mesh::ChunkBuild& Built = Made.Built;
	Chunk = Built.chunk;
	for (int32 S = 0; S < yr::mesh::kSurfaces; ++S)
	{
		UMaterialInterface* Material = Library ? Library->Get(static_cast<yr::mesh::Surface>(S)) : nullptr;
		if (Made.Sections[S].I.Num() == 0 || !YRUpload::CanShow(S, Material)) Surfaces->ClearMeshSection(S);
		else YRUpload::ShowSection(Surfaces, S, Made.Sections[S], Material);
	}
	Collision->SetTurnedBoxes(Built.solid);
	for (int32 K = 0; K < 2; ++K)
	{
		FTubes& T = Tubes[K];
		T.Section = static_cast<int32>(Built.lens[K]);
		T.Mesh = Built.main.surf[static_cast<size_t>(Built.lens[K])];
		T.Lamps = K == 0 ? Built.cold : Built.warm;
		T.Shown.assign(T.Lamps.size(), -1.f);
		const YRUpload::FSection& Sec = Made.Sections[T.Section];
		T.V = Sec.V; T.N = Sec.N;
		T.UV0 = Sec.UV0; T.UV1 = Sec.UV1;
	}
	SetActorHiddenInGame(false);
	SetActorEnableCollision(true);
}

void AYRPlanChunk::ShowLamps(const std::vector<float>& Brightness)
{
	for (int32 K = 0; K < 2; ++K)
	{
		FTubes& T = Tubes[K];
		if (T.Mesh.Empty()) continue;
		bool bChanged = false;
		for (size_t L = 0; L < T.Lamps.size(); ++L)
		{
			const float Now = Brightness[static_cast<size_t>(T.Lamps[L].fixture)];
			bChanged |= Now != T.Shown[L];
			T.Shown[L] = Now;
		}
		if (!bChanged) continue;
		yr::mesh::SetLensBrightness(T.Mesh, T.Lamps, Brightness);
		TArray<FLinearColor> Now;
		YRUpload::Colours(T.Mesh, Now);
		Surfaces->UpdateMeshSection_LinearColor(T.Section, T.V, T.N, T.UV0, T.UV1, TArray<FVector2D>(), TArray<FVector2D>(), Now, TArray<FProcMeshTangent>(), false);
	}
}

void AYRPlanChunk::Park()
{
	Chunk = -1;
	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);
	Surfaces->ClearAllMeshSections();
	Collision->ClearBoxes();
	for (FTubes& T : Tubes) T = FTubes();
}

// ---------------------------------------------------------------------------------------- a door

AYRPlanDoor::AYRPlanDoor()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	RootComponent = Root;
	Leaf = YRUpload::MakeMesh(this, TEXT("Leaf"), Root);
	Fixture0 = YRUpload::MakeMesh(this, TEXT("Fixture0"), Root);
	Fixture1 = YRUpload::MakeMesh(this, TEXT("Fixture1"), Root);
	LeafCollision = YRUpload::MakeCollision(this, TEXT("LeafCollision"), Root);
	Front = YRUpload::MakeMesh(this, TEXT("Front"), Root);
	FrontCollision = YRUpload::MakeCollision(this, TEXT("FrontCollision"), Root);
}

void AYRPlanDoor::Build(const yr::mesh::DoorLeaf& Built, const UYRMaterialLibrary* InLibrary)
{
	Library = InLibrary;
	YRUpload::ShowPiece(Leaf, Built.piece, Library);
	Leaf->SetRelativeLocation(YRConv::ToUE(Built.x, Built.z));
	Turn = Built.swing * yr::mesh::kExitSwingDeg; // from +x towards +z is from X towards Y: a positive yaw
	LeafCollision->SetTurnedBoxes({Built.shut});
}

void AYRPlanDoor::Fit(int32 Which, const yr::mesh::Piece& Piece) { YRUpload::ShowPiece(Which ? Fixture1 : Fixture0, Piece, Library); }

void AYRPlanDoor::Wall(const yr::mesh::ChunkBuild& Built)
{
	YRUpload::ShowPiece(Front, Built.main, Library);
	FrontCollision->SetTurnedBoxes(Built.solid);
}

void AYRPlanDoor::Hide(bool bHide)
{
	Front->SetVisibility(bHide);
	FrontCollision->SetSolid(bHide);
	for (UProceduralMeshComponent* Part : {Leaf.Get(), Fixture0.Get(), Fixture1.Get()}) Part->SetVisibility(!bHide);
}

void AYRPlanDoor::Swing(double Open)
{
	Leaf->SetRelativeRotation(FRotator(0.0, Turn * Open, 0.0));
	LeafCollision->SetSolid(Open < 0.7);
}

// ---------------------------------------------------------------------------------------- the level

std::vector<yr::mesh::TurnedBox> UYRPlanLevel::GroundBoxes() const
{
	return {yr::mesh::TurnedBox{Map->w / 2, Map->d / 2, 0.0, Map->w / 2 + 5.0, Map->d / 2 + 5.0, -1.0, 0.0}};
}

float UYRPlanLevel::LampNow(int32 Lamp) const
{
	const yr::plan::Lamp& L = Map->lamps[static_cast<size_t>(Lamp)];
	return static_cast<float>(yr::TubeLight(L.key, L.style, Time));
}

USoundBase* UYRPlanLevel::StrikeSound() const { return Library->Flicker(); }

void UYRPlanLevel::Open(AYRLightRig* InRig, UYRMaterialLibrary* InLibrary, UAudioComponent* InHum, USoundAttenuation* InRange)
{
	Rig = InRig;
	Library = InLibrary;
	Hum = InHum;
	Range = InRange;
	Field = yr::plan::LampField((Rig ? Rig->ReachCm(Style.RadiusCm) : Style.RadiusCm) / YRConv::M);
	Burning.assign(Map->lamps.size(), 0.f);
	Work = std::make_shared<FYRChunkWork>();
	PowerChanged();

	// one floor for the whole map: it never has to be streamed
	FActorSpawnParameters P;
	P.Name = MakeUniqueObjectName(GetWorld()->PersistentLevel, AActor::StaticClass(), TEXT("YRGround"));
	Ground = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, P);
	if (!Ground) return;
	UYRCollisionSet* Floor = NewObject<UYRCollisionSet>(Ground, TEXT("Floor"));
	Ground->SetRootComponent(Floor);
	Floor->RegisterComponent();
	Floor->SetTurnedBoxes(GroundBoxes());

	if (Style.MistPerM <= 0.f) return;
	P.Name = MakeUniqueObjectName(GetWorld()->PersistentLevel, AExponentialHeightFog::StaticClass(), TEXT("YRMist"));
	Mist = GetWorld()->SpawnActor<AExponentialHeightFog>(AExponentialHeightFog::StaticClass(), FTransform::Identity, P); // it is thickest at its own height
	UExponentialHeightFogComponent* Fog = Mist ? Mist->GetComponent() : nullptr;
	if (!Fog) return;
	// The engine lets through 2^-(ln 2 * density/1000 * cm) along the ground, and halves the density every 1000/falloff cm.
	constexpr float kLn2 = 0.6931472f;
	Fog->SetFogDensity(Style.MistPerM / (kLn2 * kLn2) * 1000.f / static_cast<float>(YRConv::M));
	Fog->SetFogHeightFalloff(1000.f / (Style.MistHalfM * static_cast<float>(YRConv::M)));
	Fog->SetFogInscatteringColor(Style.Mist);
	Fog->SetFogMaxOpacity(1.f);
	Fog->SetStartDistance(0.f);
}

void UYRPlanLevel::Close()
{
	for (auto& KV : Chunks) if (KV.Value) KV.Value->Destroy();
	for (AYRPlanChunk* C : Pool) if (C) C->Destroy();
	Chunks.Reset();
	Pool.Reset();
	Work.reset();
	Ready.clear();
	Asked.Reset();
	Renewing.Reset();
	if (Ground) Ground->Destroy();
	Ground = nullptr;
	if (Mist) Mist->Destroy();
	Mist = nullptr;
}

void UYRPlanLevel::PowerChanged()
{
	Power.resize(Map->lamps.size());
	for (size_t K = 0; K < Power.size(); ++K) Power[K] = LampPower(static_cast<int32>(K));
	LookAgain();
}

int32 UYRPlanLevel::ShowsNow(float DeltaSeconds) const { return UYRSettings::Get().BuildsPerFrame; }

void UYRPlanLevel::StateChanged()
{
	++Edition;
	Ready.clear();
}

void UYRPlanLevel::Renew(int32 Chunk)
{
	if (!Chunks.Contains(Chunk)) return;
	if (!Wanted.Contains(Chunk)) { Drop(Chunk); return; } // out of reach and out of sight: it comes back as it is then
	Renewing.Add(Chunk);
	Ask(Chunk);
}

void UYRPlanLevel::Ask(int32 Chunk)
{
	const int32* Since = Asked.Find(Chunk);
	if (!Work || Ready.count(Chunk) || (Since && *Since == Edition)) return;
	const int32 Most = FMath::Clamp(FPlatformMisc::NumberOfCores() - 2, 1, 6);
	{
		const std::lock_guard<std::mutex> Guard(Work->Lock);
		if (Work->Running >= Most) return;
		++Work->Running;
	}
	Asked.Add(Chunk, Edition);
	Async(EAsyncExecution::ThreadPool, [Job = ChunkWork(Chunk), To = Work, Chunk, Now = Edition, bFlip = UYRSettings::Get().bFlipWinding]()
	{
		const FYRChunkReadyPtr Made = std::make_shared<const FYRChunkReady>(Job(), bFlip);
		const std::lock_guard<std::mutex> Guard(To->Lock);
		std::pair<int32, FYRChunkReadyPtr>& Slot = To->Done[Chunk];
		if (!Slot.second || Slot.first < Now) Slot = std::make_pair(Now, Made); // one asked for earlier may be done later
		--To->Running;
	});
}

void UYRPlanLevel::Collect()
{
	if (!Work) return;
	std::map<int32, std::pair<int32, FYRChunkReadyPtr>> Done;
	{
		const std::lock_guard<std::mutex> Guard(Work->Lock);
		Done.swap(Work->Done);
	}
	for (auto& KV : Done)
	{
		const int32* Since = Asked.Find(KV.first);
		if (!Since || *Since != KV.second.first) continue; // it was asked for again since
		Asked.Remove(KV.first);
		if (KV.second.first == Edition) Ready[KV.first] = KV.second.second;
	}
}

void UYRPlanLevel::Drop(int32 Chunk)
{
	TObjectPtr<AYRPlanChunk> A;
	LastWanted.Remove(Chunk);
	Renewing.Remove(Chunk);
	if (!Chunks.RemoveAndCopyValue(Chunk, A) || !A) return;
	A->Park();
	Pool.Add(A);
}

void UYRPlanLevel::Put(int32 Chunk, const FYRChunkReady& Made)
{
	const double T0 = FPlatformTime::Seconds();
	const TObjectPtr<AYRPlanChunk>* Found = Chunks.Find(Chunk);
	AYRPlanChunk* A = Found ? Found->Get() : nullptr;
	if (!A)
	{
		if (Pool.Num()) A = Pool.Pop();
		else
		{
			FActorSpawnParameters P;
			P.Name = MakeUniqueObjectName(GetWorld()->PersistentLevel, AYRPlanChunk::StaticClass(), TEXT("YRChunk"));
			A = GetWorld()->SpawnActor<AYRPlanChunk>(AYRPlanChunk::StaticClass(), FTransform::Identity, P);
		}
		if (!A) return;
		Chunks.Add(Chunk, A);
	}
#if WITH_EDITOR
	A->SetActorLabel(FString::Printf(TEXT("Chunk_%03d"), Chunk));
#endif
	A->Show(Made, Library);
	for (int K : Map->chunks[static_cast<size_t>(Chunk)].lamps)
		Burning[static_cast<size_t>(K)] = Power[static_cast<size_t>(K)] * LampNow(K);
	A->ShowLamps(Burning);
	Renewing.Remove(Chunk);
	++Builds;
	LastBuildMs = static_cast<float>(Ms(T0));
}

void UYRPlanLevel::Prepare(const FVector& Where, double WithinM)
{
	double X, Z;
	YRConv::FromUE(Where, X, Z);
	bAsked = false;
	Want(X, Z);
	Collect();
	// all of it at once, on every core
	TArray<int32> Now;
	for (int32 C : Wanted)
		if (!Chunks.Contains(C) && !Ready.count(C) && GapTo(Map->chunks[static_cast<size_t>(C)], yr::plan::P2{X, Z}) <= WithinM) Now.Add(C);
	std::vector<FYRChunkJob> Jobs;
	for (int32 C : Now) Jobs.push_back(ChunkWork(C));
	std::vector<FYRChunkReadyPtr> Made(Jobs.size());
	const bool bFlip = UYRSettings::Get().bFlipWinding;
	ParallelFor(Now.Num(), [&](int32 K) { Made[static_cast<size_t>(K)] = std::make_shared<const FYRChunkReady>(Jobs[static_cast<size_t>(K)](), bFlip); });
	for (int32 K = 0; K < Now.Num(); ++K) Ready[Now[K]] = Made[static_cast<size_t>(K)];
	Stream(X, Z, 0, WithinM);
	LookAgain();
}

void UYRPlanLevel::Want(double X, double Z)
{
	const yr::plan::P2 Q{X, Z};
	if (bAsked && yr::plan::Length(Q - AskedAt) <= 1.0) return;
	bAsked = true;
	AskedAt = Q;
	Wanted.Reset();
	TSet<int32> In;
	const auto Round = [&](yr::plan::P2 From, double Near)
	{
		TArray<TPair<double, int32>> Some;
		for (int C : Map->Around(From, Near, Style.SightM))
			if (!In.Contains(C)) { In.Add(C); Some.Add(TPair<double, int32>(GapTo(Map->chunks[static_cast<size_t>(C)], From), C)); }
		Some.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key; });
		for (const TPair<double, int32>& C : Some) Wanted.Add(C.Value);
	};
	Round(Q, Style.bOpenAir ? Style.SightM : kNearM);
	// close to a folded passage, the surroundings of the one it comes out of are made ready too
	for (const yr::plan::Fold& F : Map->folds)
		if (F.to >= 0 && yr::plan::Length(yr::plan::P2{F.x, F.z} - Q) < kNearM)
		{
			const yr::plan::Fold& Other = Map->folds[static_cast<size_t>(F.to)];
			Round(yr::plan::P2{Other.x, Other.z}, 8.0);
		}
}

void UYRPlanLevel::Stream(double X, double Z, int32 Budget, double MustM)
{
	Want(X, Z);
	Collect();
	const yr::plan::P2 Q{X, Z};
	int32 Shown = 0;
	for (int32 C : Wanted)
	{
		LastWanted.Add(C, Time);
		const bool bUp = Chunks.Contains(C);
		if (bUp && !Renewing.Contains(C)) continue;
		const bool bMust = !bUp && GapTo(Map->chunks[static_cast<size_t>(C)], Q) <= MustM;
		const auto Found = Ready.find(C);
		if (Found == Ready.end() && !bMust) { Ask(C); continue; }
		if (Shown >= Budget && !bMust) continue; // the workers go on meanwhile
		// one that is needed at once may be nearly done by a worker; making it here again costs no more than waiting would
		const FYRChunkReadyPtr Made = Found != Ready.end() ? Found->second : std::make_shared<const FYRChunkReady>(BuildChunk(C), UYRSettings::Get().bFlipWinding);
		if (Found != Ready.end()) Ready.erase(Found);
		Put(C, *Made);
		++Shown;
	}
	for (auto It = Ready.begin(); It != Ready.end();) { if (Wanted.Contains(It->first)) ++It; else It = Ready.erase(It); }
	TArray<int32> Old;
	for (auto& KV : Chunks)
	{
		const double* Last = LastWanted.Find(KV.Key);
		if (!Last || Time - *Last > kKeepSeconds) Old.Add(KV.Key);
	}
	for (int32 C : Old) Drop(C);
}

void UYRPlanLevel::Tick(APawn* Pawn, const yr::Camera2D& Cam, float DeltaSeconds)
{
	Time += DeltaSeconds;
	const double T0 = FPlatformTime::Seconds();
	double X, Z;
	YRConv::FromUE(Pawn->GetActorLocation(), X, Z);
	Stream(X, Z, ShowsNow(DeltaSeconds), 4.0);
	LastStreamingMs = static_cast<float>(Ms(T0));

	const double T1 = FPlatformTime::Seconds();
	UpdateLamps(Cam);
	UpdateLights(Cam, DeltaSeconds);
	LastLightingMs = static_cast<float>(Ms(T1));
	Noises(Cam);
}

void UYRPlanLevel::UpdateLamps(const yr::Camera2D& Cam)
{
	USoundBase* Strike = StrikeSound();
	for (auto& KV : Chunks)
	{
		if (!KV.Value) continue;
		for (int K : Map->chunks[static_cast<size_t>(KV.Key)].lamps)
		{
			const yr::plan::Lamp& L = Map->lamps[static_cast<size_t>(K)];
			float& Now = Burning[static_cast<size_t>(K)];
			const float Was = Now, Full = Power[static_cast<size_t>(K)];
			Now = Full > 0.f ? Full * LampNow(K) : 0.f;
			if (Was > 0.02f || Now < 0.05f || Time < NextStrike || !Strike) continue;
			if (FMath::Square(L.x - Cam.x) + FMath::Square(L.z - Cam.z) > 11.0 * 11.0) continue;
			UGameplayStatics::PlaySoundAtLocation(this, Strike, YRConv::ToUE(L.x, L.z, L.y), 0.35f, FMath::FRandRange(0.9f, 1.15f), 0.f, Range);
			NextStrike = Time + 0.9; // with several lamps about, not a rattle
		}
		KV.Value->ShowLamps(Burning); // tubes are only sent when one changed
	}
	if (!Rig) return;
	for (int32 K = 0; K < SlotLamp.Num(); ++K)
	{
		if (SlotLamp[K] == yr::kNoFixture) continue;
		const size_t L = static_cast<size_t>(SlotLamp[K]);
		Rig->SetShare(K, Power[L] > 0.f ? Burning[L] / Power[L] : 0.f);
	}
}

void UYRPlanLevel::UpdateLights(const yr::Camera2D& Cam, float DeltaSeconds)
{
	const UYRSettings& Cfg = UYRSettings::Get();
	LightTimer += DeltaSeconds;
	for (int32 N = 0; N < Cfg.LeakChecksPerFrame && Pending.Num() > 0; ++N) Field.Get(*Map, Pending.Pop());
	const yr::plan::P2 Eye{Cam.x, Cam.z};
	if (!Rig || (LightTimer < 0.25 && !Field.NeedsLook(Eye, Cam.yaw))) return;
	LightTimer = 0;

	// candidates: lamps with current whose light falls on floor in view; those in plain sight rank ahead
	Field.Look(*Map, Eye, Cam.yaw, Cam.hfov, Style.SightM);
	const yr::plan::P2 Ahead{-FMath::Sin(Cam.yaw), -FMath::Cos(Cam.yaw)};
	std::vector<yr::LightCandidate> Cands;
	TArray<TPair<double, int32>> Unknown;
	int32 NearLit = 0;
	for (auto& KV : Chunks)
		for (int K : Map->chunks[static_cast<size_t>(KV.Key)].lamps)
		{
			const yr::plan::Lamp& L = Map->lamps[static_cast<size_t>(K)];
			if (Power[static_cast<size_t>(K)] <= 0.01f) continue;
			const yr::plan::P2 At{L.x, L.z};
			const double Away = yr::plan::Length(At - Eye);
			if (Away > Style.SightM) continue;
			if (Away < 8.0 && Burning[static_cast<size_t>(K)] > 0.1f) ++NearLit; // heard while it burns
			const yr::plan::LampReach* Known = Field.Find(K);
			if (!Known) Unknown.Add(TPair<double, int32>(Away, K));
			const bool bOver = GoesOver(K);
			const bool bShows = bOver ? yr::plan::Dot(At - Eye, Ahead) >= -Field.Reach() : Known ? Field.Lights(*Known) : Field.Seen(At);
			if (!bShows && !Rig->IsReal()) continue;
			yr::LightCandidate C;
			C.key = static_cast<uint64_t>(K);
			// real light comes round corners from the others too, for as many as there is room for
			C.rank = Away * (bOver || Map->Sees(Eye, At) ? 1.0 : 2.0) + (bShows ? 0.0 : 100.0) + (!Rig->IsReal() && GivesWay(K) ? 100.0 : 0.0);
			C.leakR = Known ? Known->leakR : -1.0; // unknown for now: only a shadowed light may show it
			Cands.push_back(C);
		}
	Unknown.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key > B.Key; });
	Pending.Reset();
	for (const TPair<double, int32>& U : Unknown) Pending.Add(U.Value);

	const std::vector<uint64_t> Prev(SlotLamp.GetData(), SlotLamp.GetData() + SlotLamp.Num());
	const std::vector<yr::LightSlot> Slots = yr::AssignLights(Cands, Rig->NumShadowed(), Rig->Num(), Style.RadiusCm / YRConv::M, Style.MinUnshadowedCm / YRConv::M, Prev);
	SlotLamp.SetNum(Rig->Num());
	for (int32 K = 0; K < Rig->Num(); ++K)
	{
		const yr::LightSlot& S = Slots[static_cast<size_t>(K)];
		SlotLamp[K] = S.key;
		if (S.key == yr::kNoFixture)
		{
			Rig->SetLight(K, false, FVector::ZeroVector, 0.f, 0.f, FLinearColor::White, 0.f);
			Rig->SetBounce(K, false, FVector::ZeroVector, 0.f, 0.f, 0.f, 0.f, FLinearColor::White);
			continue;
		}
		const yr::plan::Lamp& L = Map->lamps[static_cast<size_t>(S.key)];
		const float Full = Power[static_cast<size_t>(S.key)], Flux = Style.Lumens * Full;
		const FLinearColor Colour = LampColour(static_cast<int32>(S.key));
		Rig->SetShare(K, Burning[static_cast<size_t>(S.key)] / Full);
		Rig->SetSource(K, LampSize(static_cast<int32>(S.key)));
		Rig->SetLight(K, true, YRConv::ToUE(L.x, L.z, L.side ? L.y : L.y - Style.DropM), static_cast<float>(S.radius * YRConv::M), Flux, Colour, static_cast<float>(FMath::RadiansToDegrees(L.turn)), L.side, HasGlass(static_cast<int32>(S.key)));
		// what the floor sends back up: a cone that at no height leaves the leak-free radius (YRLightField.h)
		const yr::plan::P2 Foot = yr::plan::FootOf(L);
		const double Rise = Map->HeightAt(Foot) - Cfg.BounceHeightCm / YRConv::M;
		const yr::BounceCone Cone = yr::plan::BounceOf(Field.Get(*Map, static_cast<int32>(S.key)), S.radius, Rise);
		const double Candela = Flux * Style.BounceFraction * yr::kBounceCandelaPerLumen * AYRLightRig::RectLightGain;
		Rig->SetBounce(K, Cone.On(), YRConv::ToUE(Foot.x, Foot.z, Cfg.BounceHeightCm / YRConv::M), static_cast<float>(FMath::RadiansToDegrees(Cone.inner)), static_cast<float>(FMath::RadiansToDegrees(Cone.outer)),
			static_cast<float>(Cone.reach * YRConv::M), static_cast<float>(Candela), Colour * Style.Floor);
	}
	if (Hum) Hum->SetVolumeMultiplier(FMath::Clamp(NearLit / 3.f, 0.f, 1.f) * Style.HumVolume);
}

void UYRPlanLevel::Somewhere(const yr::Camera2D& Cam, double From, double To, double Height, USoundBase* Sound, float Volume)
{
	if (!Sound) return;
	const double Angle = FMath::FRandRange(0.0, 2.0 * UE_DOUBLE_PI), Away = FMath::FRandRange(From, To);
	const yr::plan::P2 At{Cam.x + Away * FMath::Cos(Angle), Cam.z + Away * FMath::Sin(Angle)};
	if (Map->FloorAt(At) < 0) return; // in the solid: this one is left out
	UGameplayStatics::PlaySoundAtLocation(this, Sound, YRConv::ToUE(At.x, At.z, Height), Volume, FMath::FRandRange(0.85f, 1.15f), 0.f, Range);
}

FString UYRPlanLevel::DebugText() const
{
	int32 Boxes = 0;
	for (auto& KV : Chunks) if (KV.Value) Boxes += KV.Value->NumCollisionBoxes();
	return FString::Printf(TEXT("chunks %d of %d wanted (pool %d) | %d boxes | builds %d, last %.2f ms | streaming %.2f ms  lights %.2f ms (%d on)"),
		Chunks.Num(), Wanted.Num(), Pool.Num(), Boxes, Builds, LastBuildMs, LastStreamingMs, LastLightingMs, Rig ? Rig->NumOn() : 0);
}
