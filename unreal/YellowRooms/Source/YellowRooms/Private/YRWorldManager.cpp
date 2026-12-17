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
#include "Core/YRPassage.h"

#include <string>

DEFINE_LOG_CATEGORY_STATIC(LogYRWorld, Log, All);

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

	// generation slices measured at about 0.1-3 ms each (core tests, CPU): about one per ms of budget
	yr::DirectorConfig Cfg;
	Cfg.stepsPerUpdate = FMath::Clamp(FMath::FloorToInt(GenerationBudgetMs), 1, 8);
	Director = MakeUnique<yr::Director>(World, static_cast<uint32>(Seed) ^ 0xA5A5u, Cfg);
	Director->onCommit = [this](const std::vector<int>& Regs) { for (int R : Regs) Rebuild(R); };
}

void AYRWorldManager::BeginPlay()
{
	Super::BeginPlay();
	InitWorld();
	Materials = NewObject<UYRMaterials>(this);
	Materials->Init(static_cast<uint32>(Seed));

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
		L->SetAttenuationRadius(700.f);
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
	const APlayerController* PC = Cast<APlayerController>(Pawn->GetController());
	FVector Eye = Pawn->GetActorLocation();
	FRotator View = Pawn->GetActorRotation();
	if (PC) { PC->GetPlayerViewPoint(Eye, View); }

	HandleSeams();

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
			// make sure the destination is built before arriving
			int Owner = -1;
			World.FindPassage(To, &Owner);
			if (Owner >= 0 && !Regions.Contains(Owner)) Rebuild(Owner);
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
}

void AYRWorldManager::Rebuild(int32 R)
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
	A->Build(World, R, Materials);
	A->RefreshFixtures(World, FixtureBrightness(R));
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
			for (int R : E.regions) DirtyFixtures.Add(R);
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
	if (LightTimer < 0.25) return;
	LightTimer = 0;

	struct Cand { double D2; FVector Loc; float B; float Warmth; };
	TArray<Cand> Cands;
	double Px, Pz;
	YRConv::FromUE(Eye, Px, Pz);
	for (auto& KV : Regions)
	{
		if (!KV.Value) continue;
		const TArray<float> Bright = FixtureBrightness(KV.Key);
		const std::vector<yr::Fixture> All = yr::AllFixtures(World.Region(KV.Key).content);
		for (int32 K = 0; K < static_cast<int32>(All.size()); ++K)
		{
			if (Bright[K] <= 0.01f) continue;
			const yr::Fixture& F = All[static_cast<size_t>(K)];
			// only troffers with an unobstructed straight line to the eye on the plan get a real light
			const double D2 = (F.x - Px) * (F.x - Px) + (F.z - Pz) * (F.z - Pz);
			if (D2 > 30.0 * 30.0) continue;
			Cands.Add({D2, YRConv::ToUE(F.x, F.z, yr::kCeil - 0.05), Bright[K], static_cast<float>(F.warmth)});
		}
	}
	Cands.Sort([](const Cand& A, const Cand& B) { return A.D2 < B.D2; });
	for (int32 K = 0; K < LightPool.Num(); ++K)
	{
		URectLightComponent* L = LightPool[K];
		if (K >= Cands.Num()) { L->SetVisibility(false); continue; }
		const Cand& C = Cands[K];
		L->SetWorldLocation(C.Loc);
		L->SetIntensity(1800.f * C.B);
		L->SetLightColor(FLinearColor::LerpUsingHSV(FLinearColor(1.f, 0.97f, 0.88f), FLinearColor(1.f, 0.90f, 0.72f), C.Warmth));
		L->SetVisibility(true);
	}
	if (Hum)
	{
		int32 Near = 0;
		for (const Cand& C : Cands) if (C.D2 < 8.0 * 8.0) ++Near;
		Hum->Density.store(FMath::Clamp(Near / 10.f, 0.15f, 1.f));
	}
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
	Director = MakeUnique<yr::Director>(World, static_cast<uint32>(S->Seed) ^ 0xA5A5u);
	Director->onCommit = [this](const std::vector<int>& Regs) { for (int R : Regs) Rebuild(R); };
	for (auto& KV : Regions) if (KV.Value) KV.Value->Destroy();
	Regions.Reset();
	if (APawn* P = Player())
	{
		P->SetActorLocation(S->PlayerLocation, false, nullptr, ETeleportType::TeleportPhysics);
		if (AController* C = P->GetController()) C->SetControlRotation(S->PlayerRotation);
		LastPlayerPos = S->PlayerLocation;
	}
	// rebuild the player's surroundings at once so nothing is missing on the first frame
	double X, Z;
	YRConv::FromUE(S->PlayerLocation, X, Z);
	const int Here = yr::RegionIndexAt(X, Z);
	for (const yr::RegionState& R : World.regions) if (yr::PointGap(R.bounds, X, Z) < 15 || R.index == Here) Rebuild(R.index);
	return true;
}

FString AYRWorldManager::DebugText() const
{
	if (!Director) return FString();
	int32 Res = Regions.Num();
	return FString::Printf(TEXT("%s | built %d | director %.2f ms  streaming %.2f ms  lights %.2f ms"),
		UTF8_TO_TCHAR(Director->DebugLine().c_str()), Res, LastDirectorMs, LastStreamingMs, LastLightingMs);
}
