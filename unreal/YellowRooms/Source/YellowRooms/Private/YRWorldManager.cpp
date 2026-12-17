#include "YRWorldManager.h"

#include "Components/AudioComponent.h"
#include "Components/RectLightComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "YRAudio.h"
#include "YRConvert.h"
#include "YRMaterials.h"
#include "YRRegionActor.h"
#include "YRSaveGame.h"
#include "Core/YRLighting.h"
#include "Core/YRPassage.h"

#include <string>

DEFINE_LOG_CATEGORY_STATIC(LogYRWorld, Log, All);

namespace
{
	/** Below this the player has fallen through the floor (the deepest hole floor is at -160 cm). */
	constexpr double kFallLimitCm = -300.0;
	uint64 FixtureKey(int32 Region, int32 Fixture) { return (static_cast<uint64>(static_cast<uint32>(Region)) << 32) | static_cast<uint32>(Fixture); }
}

AYRWorldManager::AYRWorldManager()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AYRWorldManager::InitWorld()
{
	if (Director) return;
	const double T0 = FPlatformTime::Seconds();
	Level = yr::Level0();
	if (!yr::BuildStartingWorld(World, static_cast<uint32>(Seed), Start))
		UE_LOG(LogYRWorld, Error, TEXT("Starting world failed to build (seed %d)"), Seed);
	WorldBuildMs = static_cast<float>((FPlatformTime::Seconds() - T0) * 1000);
	UE_LOG(LogYRWorld, Log, TEXT("Level 0 logical world built in %.1f ms (seed %d, %d passages)"), WorldBuildMs, Seed, static_cast<int32>(World.PassageIds().size()));

	MakeDirector(static_cast<uint32>(Seed) ^ 0xA5A5u);
	if (!Materials)
	{
		// needed before BeginPlay: the game mode prepares the start area before spawning the player
		Materials = NewObject<UYRMaterials>(this);
		Materials->Init(static_cast<uint32>(Seed));
	}
}

void AYRWorldManager::MakeDirector(uint32 DirectorSeed)
{
	// generation slices measured at about 0.1-3 ms each (core tests, CPU): about one per ms of budget
	yr::DirectorConfig Cfg;
	Cfg.stepsPerUpdate = FMath::Clamp(FMath::FloorToInt(GenerationBudgetMs), 1, 8);
	Director = MakeUnique<yr::Director>(World, DirectorSeed, Cfg);
	Director->onCommit = [this](const std::vector<int>& Regs) { for (int R : Regs) Rebuild(R); };
}

void AYRWorldManager::PrepareArea(const FVector& Where)
{
	InitWorld();
	double X, Z;
	YRConv::FromUE(Where, X, Z);
	const int Here = yr::RegionIndexAt(X, Z);
	// everything the player could touch in the first moments, with collision ready now
	for (const yr::RegionState& R : World.regions)
		if (R.index == Here || yr::PointGap(R.rect, X, Z) < SyncCollisionDistanceM)
			Rebuild(R.index, true);
	UpdateEdges();
	LastSafePos = Where;
	bHaveSafePos = true;
}

void AYRWorldManager::BeginPlay()
{
	Super::BeginPlay();
	InitWorld();

	// rect light pool: re-assigned to the nearest lit troffers as the player moves
	for (int32 K = 0; K < LightBudget; ++K)
	{
		URectLightComponent* L = NewObject<URectLightComponent>(this);
		L->SetupAttachment(RootComponent);
		L->SetMobility(EComponentMobility::Movable);
		L->SetIntensityUnits(ELightUnits::Lumens);
		L->SetSourceWidth(110.f);
		L->SetSourceHeight(50.f);
		L->SetBarnDoorAngle(88.f);
		L->SetAttenuationRadius(LightRadiusCm);
		L->SetCastShadows(K < ShadowedLights);
		L->SetVisibility(false);
		L->SetWorldRotation(FRotator(-90.f, 0.f, 0.f)); // facing down
		L->RegisterComponent();
		LightPool.Add(L);
	}

	Hum = NewObject<UYRHumWave>(this);
	HumComponent = UGameplayStatics::CreateSound2D(this, Hum, 1.f, 1.f, 0.f, nullptr, true, false);
	if (HumComponent) HumComponent->Play();
}

void AYRWorldManager::EndPlay(const EEndPlayReason::Type Reason)
{
	if (HumComponent) HumComponent->Stop();
	Super::EndPlay(Reason);
}

FVector AYRWorldManager::StartLocation() const { return YRConv::ToUE(Start.x, Start.z, 0.0) + FVector(0, 0, 100); }
FRotator AYRWorldManager::StartRotation() const { return FRotator(0.f, static_cast<float>(YRConv::YawToUE(Start.yaw)), 0.f); }

APawn* AYRWorldManager::Player() const
{
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	return PC ? PC->GetPawn() : nullptr;
}

void AYRWorldManager::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	APawn* Pawn = Player();
	if (!Pawn || !Director) return;
	if (PrereqPawn.Get() != Pawn)
	{
		// seams, rebuilds and collision are settled before the player moves in the same frame
		if (ACharacter* Ch = Cast<ACharacter>(Pawn); Ch && Ch->GetCharacterMovement()) Ch->GetCharacterMovement()->AddTickPrerequisiteActor(this);
		Pawn->AddTickPrerequisiteActor(this);
		PrereqPawn = Pawn;
	}
	const APlayerController* PC = Cast<APlayerController>(Pawn->GetController());
	FVector Eye = Pawn->GetActorLocation();
	FRotator View = Pawn->GetActorRotation();
	if (PC) { PC->GetPlayerViewPoint(Eye, View); }

	HandleSeams();
	GuardFall(Pawn);

	// director: observe, decide, generate a slice, commit what nobody can see
	const double T0 = FPlatformTime::Seconds();
	yr::Camera2D Cam;
	YRConv::FromUE(Eye, Cam.x, Cam.z);
	Cam.yaw = YRConv::YawFromUE(View.Yaw);
	float HFov = 90.f;
	if (PC && PC->PlayerCameraManager) HFov = PC->PlayerCameraManager->GetFOVAngle();
	Cam.hfov = FMath::DegreesToRadians(HFov);
	const bool bMoving = Pawn->GetVelocity().Size2D() > 20.0;
	Director->Update(DeltaSeconds, Cam, bMoving);
	LastDirectorMs = static_cast<float>((FPlatformTime::Seconds() - T0) * 1000);

	for (auto& KV : Regions)
		if (KV.Value && World.Region(KV.Key).hasMotion) KV.Value->UpdateMotion(World.Region(KV.Key));

	const double T1 = FPlatformTime::Seconds();
	Stream();
	LastStreamingMs = static_cast<float>((FPlatformTime::Seconds() - T1) * 1000);

	HandleEvents();

	const double T2 = FPlatformTime::Seconds();
	UpdateLights(Eye);
	LastLightingMs = static_cast<float>((FPlatformTime::Seconds() - T2) * 1000);
}

void AYRWorldManager::HandleSeams()
{
	APawn* Pawn = Player();
	ACharacter* Ch = Cast<ACharacter>(Pawn);
	if (!Pawn) return;
	const FVector Now = Pawn->GetActorLocation();
	if (bHavePos)
	{
		double Ax, Az;
		YRConv::FromUE(LastPlayerPos, Ax, Az);
		yr::Pose B;
		YRConv::FromUE(Now, B.x, B.z);
		AController* C = Pawn->GetController();
		const FRotator Ctrl = C ? C->GetControlRotation() : Pawn->GetActorRotation();
		B.yaw = YRConv::YawFromUE(Ctrl.Yaw);
		std::string From, To;
		if (Director->CrossSeams(Ax, Az, B, &From, &To))
		{
			// identical surroundings on both sides of the seam: carry position, heading and velocity
			const double OldYaw = Ctrl.Yaw, NewYaw = YRConv::YawToUE(B.yaw);
			const FVector Target(B.x * YRConv::M, B.z * YRConv::M, Now.Z);
			// make sure the destination is built, with collision, before arriving
			int Owner = -1;
			World.FindPassage(To, &Owner);
			if (Owner >= 0)
			{
				const TObjectPtr<AYRRegionActor>* Found = Regions.Find(Owner);
				const AYRRegionActor* Dest = Found ? Found->Get() : nullptr;
				if (!Dest || Dest->BuiltVersion != World.Region(Owner).version || !Dest->CollisionSettled(GetWorld()->GetTimeSeconds(), CollisionGraceSeconds))
					Rebuild(Owner, true);
				UpdateEdges();
			}
			Pawn->SetActorLocation(Target, false, nullptr, ETeleportType::TeleportPhysics);
			if (C) C->SetControlRotation(FRotator(Ctrl.Pitch, static_cast<float>(NewYaw), Ctrl.Roll));
			if (Ch && Ch->GetCharacterMovement())
				Ch->GetCharacterMovement()->Velocity = FRotator(0.f, static_cast<float>(NewYaw - OldYaw), 0.f).RotateVector(Ch->GetCharacterMovement()->Velocity);
			UE_LOG(LogYRWorld, Verbose, TEXT("seam %s -> %s"), UTF8_TO_TCHAR(From.c_str()), UTF8_TO_TCHAR(To.c_str()));
			LastPlayerPos = Target;
			return;
		}
	}
	LastPlayerPos = Now;
	bHavePos = true;
}

void AYRWorldManager::Stream()
{
	Residency = yr::ComputeResidency(World, Director->obs.playerRegion, Director->obs.x, Director->obs.z, Director->visible, Director->graphDist);
	// seam destinations of resident passages are resident too (nothing to load when crossing)
	for (const auto& Link : World.topology.Links())
	{
		int A = -1, B = -1;
		World.FindPassage(Link.first, &A);
		World.FindPassage(Link.second, &B);
		if (A >= 0 && B >= 0 && Residency[static_cast<size_t>(A)] != yr::Residency::Dormant && Residency[static_cast<size_t>(B)] == yr::Residency::Dormant)
			Residency[static_cast<size_t>(B)] = yr::Residency::Preload;
	}
	// build in priority order, a few per frame; release dormant ones (never the whole world)
	int32 Built = 0;
	for (yr::Residency Want : {yr::Residency::Active, yr::Residency::Visible, yr::Residency::Preload})
		for (size_t K = 0; K < Residency.size() && Built < BuildsPerFrame; ++K)
		{
			if (Residency[K] != Want) continue;
			const int32 R = static_cast<int32>(K);
			TObjectPtr<AYRRegionActor>* Found = Regions.Find(R);
			if (!Found || !*Found || (*Found)->BuiltVersion != World.Region(R).version)
			{
				// a visible region is only (re)built here if it was never built; commits rebuild on their own
				Rebuild(R);
				++Built;
			}
		}
	TArray<int32> Release;
	for (auto& KV : Regions) if (Residency[static_cast<size_t>(KV.Key)] == yr::Residency::Dormant) Release.Add(KV.Key);
	for (int32 R : Release)
	{
		if (Regions[R]) Regions[R]->Destroy();
		Regions.Remove(R);
	}
	// a region cooked asynchronously that the player has come close to before its grace period ran
	// out is rebuilt with synchronous collision (rare: async builds happen at least 8 m away)
	const double Now = GetWorld()->GetTimeSeconds();
	for (auto& KV : Regions)
	{
		AYRRegionActor* A = KV.Value;
		if (!A || A->CollisionSettled(Now, CollisionGraceSeconds)) continue;
		if (yr::PointGap(World.Region(KV.Key).rect, Director->obs.x, Director->obs.z) < 3.0) Rebuild(KV.Key, true);
	}
	UpdateEdges();
}

bool AYRWorldManager::NeedsSyncCollision(int32 R) const
{
	const APawn* Pawn = Player();
	if (!Pawn) return true; // no player yet: whatever is built now is where they will appear
	double X, Z;
	YRConv::FromUE(Pawn->GetActorLocation(), X, Z);
	return yr::PointGap(World.Region(R).rect, X, Z) < SyncCollisionDistanceM || yr::RegionIndexAt(X, Z) == R;
}

void AYRWorldManager::UpdateEdges()
{
	// Each region draws its west and north boundary lines; its east and south ones are drawn by the
	// neighbours. Where a neighbour is not built, the region shows its stand-in for those walls.
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	for (auto& KV : Regions)
	{
		AYRRegionActor* A = KV.Value;
		if (!A) continue;
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const int32 Owner = yr::EdgeOwner(KV.Key, Side);
			if (Owner < 0) continue;
			const TObjectPtr<AYRRegionActor>* Found = Regions.Find(Owner);
			const AYRRegionActor* O = Found ? Found->Get() : nullptr;
			const bool bOwnerShown = O != nullptr;
			if (!bOwnerShown)
			{
				if (A->EdgeStale(World, Side)) A->BuildEdge(World, Side, NeedsSyncCollision(KV.Key));
				A->SetEdgeActive(Side, true);
			}
			else
			{
				// the owner draws the walls now; keep the stand-in's collision until the owner's own
				// collision can be trusted (async cook), never both visible (no z-fighting)
				A->SetEdgeActive(Side, false, !O->CollisionSettled(Now, CollisionGraceSeconds));
			}
		}
	}
}

void AYRWorldManager::GuardFall(APawn* Pawn)
{
	ACharacter* Ch = Cast<ACharacter>(Pawn);
	const FVector Now = Pawn->GetActorLocation();
	if (Now.Z < kFallLimitCm && bHaveSafePos)
	{
		// should not happen (collision near the player is synchronous); recover rather than fall forever
		++FallRecoveries;
		UE_LOG(LogYRWorld, Warning, TEXT("Player fell through the floor at %s; returned to %s (recovery %d)"), *Now.ToString(), *LastSafePos.ToString(), FallRecoveries);
		double X, Z;
		YRConv::FromUE(LastSafePos, X, Z);
		const int R = yr::RegionIndexAt(X, Z);
		if (R >= 0) Rebuild(R, true);
		Pawn->SetActorLocation(LastSafePos, false, nullptr, ETeleportType::TeleportPhysics);
		if (Ch && Ch->GetCharacterMovement()) Ch->GetCharacterMovement()->Velocity = FVector::ZeroVector;
		LastPlayerPos = LastSafePos;
		return;
	}
	if (Ch && Ch->GetCharacterMovement() && Ch->GetCharacterMovement()->IsMovingOnGround() && Now.Z > 0.0)
	{
		LastSafePos = Now;
		bHaveSafePos = true;
	}
}

void AYRWorldManager::Rebuild(int32 R, bool bForceSync)
{
	TObjectPtr<AYRRegionActor>* Found = Regions.Find(R);
	AYRRegionActor* A = Found ? Found->Get() : nullptr;
	if (!A)
	{
		FActorSpawnParameters P;
		P.Name = MakeUniqueObjectName(GetWorld(), AYRRegionActor::StaticClass(), *FString::Printf(TEXT("Region_%d"), R));
		A = GetWorld()->SpawnActor<AYRRegionActor>(AYRRegionActor::StaticClass(), FTransform::Identity, P);
		Regions.Add(R, A);
	}
	const bool bSync = bForceSync || NeedsSyncCollision(R);
	A->Build(World, R, Materials, bSync);
	A->RefreshFixtures(World, FixtureBrightness(R));
	++(bSync ? SyncBuilds : AsyncBuilds);
}

TArray<float> AYRWorldManager::FixtureBrightness(int32 R) const
{
	TArray<float> Out;
	const std::vector<yr::Fixture> All = yr::AllFixtures(World.Region(R).content);
	const TPair<float, double>* S = Sag.Find(R);
	const float SagK = S && World.time < S->Value ? S->Key : 1.f;
	for (const yr::Fixture& F : All)
	{
		float B = F.off ? 0.f : static_cast<float>(F.intensity) * SagK;
		if (!F.off && F.flicker >= 0)
		{
			// restrained, irregular flicker: brief dips, mostly steady
			const double T = World.time * (3.1 + F.flicker * 0.7) + F.flicker * 17.0;
			const double Dip = FMath::Sin(T) * FMath::Sin(T * 2.3 + 1.0) * FMath::Sin(T * 0.37);
			if (Dip > 0.82) B *= 0.15f;
		}
		Out.Add(B);
	}
	return Out;
}

void AYRWorldManager::HandleEvents()
{
	while (!Director->events.empty())
	{
		const yr::WorldEvent E = Director->events.front();
		Director->events.pop_front();
		switch (E.type)
		{
		case yr::EventType::Warning:
			if (E.what == "light-sag")
				for (int R : E.regions) { Sag.Add(R, TPair<float, double>(0.55f, World.time + 3.0)); DirtyFixtures.Add(R); }
			else if (E.what == "sound")
			{
				// deliberately from the wrong side (the core mirrors it about the player)
				USoundWaveProcedural* Cue = YRAudio::MakeCue(this, YRAudio::ECue::Knock, static_cast<uint32>(E.t * 1000));
				UGameplayStatics::PlaySoundAtLocation(this, Cue, YRConv::ToUE(E.x, E.z, 1.5), 0.7f);
			}
			break;
		case yr::EventType::Topology:
		{
			USoundWaveProcedural* Cue = YRAudio::MakeCue(this, YRAudio::ECue::Buzz, static_cast<uint32>(E.t * 1000));
			UGameplayStatics::PlaySound2D(this, Cue, 0.25f);
			break;
		}
		case yr::EventType::Commit:
		case yr::EventType::MotionStart:
		case yr::EventType::MotionEnd:
			for (int R : E.regions) DirtyFixtures.Add(R);
			// walls changed: leak-free radii near them are no longer known
			LeakCache.Reset();
			PendingLeak.Reset();
			break;
		default: break;
		}
	}
}

void AYRWorldManager::UpdateLights(const FVector& Eye)
{
	LightTimer += GetWorld()->GetDeltaSeconds();
	// flickering and sagging troffers are refreshed every frame; the light pool four times a second
	for (auto& KV : Regions)
	{
		if (!KV.Value) continue;
		bool bAnimated = DirtyFixtures.Contains(KV.Key) || Sag.Contains(KV.Key);
		if (!bAnimated) for (const yr::Fixture& F : World.Region(KV.Key).content.fixtures) if (F.flicker >= 0 && !F.off) { bAnimated = true; break; }
		if (bAnimated) KV.Value->RefreshFixtures(World, FixtureBrightness(KV.Key));
	}
	DirtyFixtures.Reset();
	for (auto It = Sag.CreateIterator(); It; ++It) if (World.time > It->Value.Value) { DirtyFixtures.Add(It->Key); It.RemoveCurrent(); }
	// leak-free radii asked for by the last pool refresh, a few per frame (no spike on refresh)
	for (int32 N = 0; N < LeakChecksPerFrame && PendingLeak.Num() > 0; ++N)
	{
		const uint64 Key = PendingLeak.Pop();
		const int32 R = static_cast<int32>(Key >> 32), K = static_cast<int32>(Key & 0xffffffffu);
		if (LeakCache.Contains(Key) || !Regions.Contains(R)) continue;
		const std::vector<yr::Fixture> All = yr::AllFixtures(World.Region(R).content);
		if (K < 0 || K >= static_cast<int32>(All.size())) continue;
		const yr::Fixture& F = All[static_cast<size_t>(K)];
		LeakCache.Add(Key, static_cast<float>(yr::LeakFreeRadius(World.occ, F.x, F.z, LightRadiusCm / YRConv::M)));
	}
	if (LightTimer < 0.25) return;
	LightTimer = 0;

	// candidates: lit troffers within 30 m in regions the player can see into; those in plain view
	// of the eye rank ahead of ones seen only through their region
	double Px, Pz;
	YRConv::FromUE(Eye, Px, Pz);
	TArray<yr::LightCandidate> Cands;
	TMap<uint64, TPair<FVector, float>> Info; // key -> location, warmth
	TMap<uint64, float> BrightOf;
	int32 NearLit = 0;
	const std::vector<uint8_t>& Vis = Director->visible;
	for (auto& KV : Regions)
	{
		if (!KV.Value) continue;
		const bool bSeen = KV.Key == Director->obs.playerRegion || (static_cast<size_t>(KV.Key) < Vis.size() && Vis[static_cast<size_t>(KV.Key)]);
		const TArray<float> Bright = FixtureBrightness(KV.Key);
		const std::vector<yr::Fixture> All = yr::AllFixtures(World.Region(KV.Key).content);
		for (int32 K = 0; K < static_cast<int32>(All.size()); ++K)
		{
			if (Bright[K] <= 0.01f) continue;
			const yr::Fixture& F = All[static_cast<size_t>(K)];
			const double D2 = (F.x - Px) * (F.x - Px) + (F.z - Pz) * (F.z - Pz);
			if (D2 < 8.0 * 8.0) ++NearLit;
			if (!bSeen || D2 > 30.0 * 30.0) continue;
			yr::LightCandidate C;
			C.key = FixtureKey(KV.Key, K);
			const bool bInSight = yr::LineOfSight(World.occ, Px, Pz, F.x, F.z);
			C.rank = FMath::Sqrt(D2) * (bInSight ? 1.0 : 2.0);
			const float* Known = LeakCache.Find(C.key);
			C.leakR = Known ? *Known : -1.0; // unknown for now: only a shadowed light may show it
			if (!Known) PendingLeak.AddUnique(C.key);
			Cands.Add(C);
			Info.Add(C.key, TPair<FVector, float>(YRConv::ToUE(F.x, F.z, yr::kCeil - 0.05), static_cast<float>(F.warmth)));
			BrightOf.Add(C.key, Bright[K]);
		}
	}
	const int32 Shadowed = FMath::Clamp(ShadowedLights, 0, LightPool.Num());
	std::vector<uint64_t> Prev(SlotFixture.GetData(), SlotFixture.GetData() + SlotFixture.Num());
	const std::vector<yr::LightSlot> Slots = yr::AssignLights(std::vector<yr::LightCandidate>(Cands.GetData(), Cands.GetData() + Cands.Num()),
		Shadowed, LightPool.Num(), LightRadiusCm / YRConv::M, MinUnshadowedRadiusCm / YRConv::M, Prev);
	SlotFixture.SetNum(LightPool.Num());
	for (int32 K = 0; K < LightPool.Num(); ++K)
	{
		URectLightComponent* L = LightPool[K];
		const yr::LightSlot& S = Slots[static_cast<size_t>(K)];
		SlotFixture[K] = S.key;
		if (S.key == yr::kNoFixture) { if (L->IsVisible()) L->SetVisibility(false); continue; }
		const TPair<FVector, float>& I = Info[S.key];
		L->SetWorldLocation(I.Key);
		L->SetAttenuationRadius(static_cast<float>(S.radius * YRConv::M));
		L->SetIntensity(1800.f * BrightOf[S.key]);
		L->SetLightColor(FLinearColor::LerpUsingHSV(FLinearColor(1.f, 0.97f, 0.88f), FLinearColor(1.f, 0.90f, 0.72f), I.Value));
		if (!L->IsVisible()) L->SetVisibility(true);
	}
	if (Hum) Hum->Density.store(FMath::Clamp(NearLit / 10.f, 0.15f, 1.f));
}

bool AYRWorldManager::ToggleSwitch(UPrimitiveComponent* Switch)
{
	for (auto& KV : Regions)
	{
		if (!KV.Value) continue;
		if (const int32* Group = KV.Value->Switches.Find(Switch))
		{
			yr::RegionState& Reg = World.Region(KV.Key);
			if (World.blackout.count(KV.Key)) return false; // dead wiring in the unlit section
			bool AnyOn = false;
			for (const yr::Fixture& F : Reg.content.fixtures) if (F.group == *Group && !F.off) AnyOn = true;
			for (yr::Fixture& F : Reg.content.fixtures) if (F.group == *Group) F.off = AnyOn;
			// logical state changed (saved with the world); geometry unaffected
			KV.Value->RefreshFixtures(World, FixtureBrightness(KV.Key));
			USoundWaveProcedural* Cue = YRAudio::MakeCue(this, YRAudio::ECue::Tick, 7);
			UGameplayStatics::PlaySoundAtLocation(this, Cue, Switch->GetComponentLocation(), 0.8f);
			return true;
		}
	}
	return false;
}

bool AYRWorldManager::SaveToSlot(const FString& Slot)
{
	UYRSaveGame* S = Cast<UYRSaveGame>(UGameplayStatics::CreateSaveGameObject(UYRSaveGame::StaticClass()));
	S->Seed = Seed;
	S->Level = UTF8_TO_TCHAR(Level.id.c_str());
	S->WorldBlob = UTF8_TO_TCHAR(World.Serialize().c_str());
	if (APawn* P = Player()) { S->PlayerLocation = P->GetActorLocation(); S->PlayerRotation = P->GetControlRotation(); }
	return UGameplayStatics::SaveGameToSlot(S, Slot, 0);
}

bool AYRWorldManager::LoadFromSlot(const FString& Slot)
{
	UYRSaveGame* S = Cast<UYRSaveGame>(UGameplayStatics::LoadGameFromSlot(Slot, 0));
	if (!S) return false;
	yr::World Loaded;
	if (!Loaded.Deserialize(TCHAR_TO_UTF8(*S->WorldBlob))) return false;
	World = Loaded;
	// the same director configuration as a new game (generation budget)
	MakeDirector(static_cast<uint32>(S->Seed) ^ 0xA5A5u);
	for (auto& KV : Regions) if (KV.Value) KV.Value->Destroy();
	Regions.Reset();
	// per-world state that must not carry over into the loaded world
	Sag.Reset();
	DirtyFixtures.Reset();
	LeakCache.Reset();
	PendingLeak.Reset();
	SlotFixture.Reset();
	Residency.clear();
	// the player's surroundings, with collision, before the player is moved there
	PrepareArea(S->PlayerLocation);
	if (APawn* P = Player())
	{
		P->SetActorLocation(S->PlayerLocation, false, nullptr, ETeleportType::TeleportPhysics);
		if (AController* C = P->GetController()) C->SetControlRotation(S->PlayerRotation);
		LastPlayerPos = S->PlayerLocation;
	}
	return true;
}

FString AYRWorldManager::DebugText() const
{
	if (!Director) return FString();
	int32 Res = Regions.Num();
	return FString::Printf(TEXT("%s | built %d (sync %d, async %d) | director %.2f ms  streaming %.2f ms  lights %.2f ms | fall recoveries %d"),
		UTF8_TO_TCHAR(Director->DebugLine().c_str()), Res, SyncBuilds, AsyncBuilds, LastDirectorMs, LastStreamingMs, LastLightingMs, FallRecoveries);
}
