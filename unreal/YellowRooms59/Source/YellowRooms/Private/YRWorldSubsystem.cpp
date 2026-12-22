#include "YRWorldSubsystem.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Engine/Level.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "ProceduralMeshComponent.h"
#include "Sound/SoundBase.h"
#include "YRCollisionSet.h"
#include "YRConvert.h"
#include "YRLightRig.h"
#include "YRMaterialLibrary.h"
#include "YRRegionActor.h"
#include "YRSaveGame.h"
#include "YRSettings.h"
#include "Core/YRLightField.h"
#include "Core/YRLighting.h"
#include "Core/YRPassage.h"
#include "Mesh/YRRegionMesh.h"

#include <string>

DEFINE_LOG_CATEGORY_STATIC(LogYRWorld, Log, All);

namespace
{
	/** Below this the player has fallen out of the world (the deepest hole floor is at -160 cm). */
	constexpr double kFallLimitCm = -300.0;
	double Ms(double Since) { return (FPlatformTime::Seconds() - Since) * 1000.0; }
}

void FYRWorldTickFunction::ExecuteTick(float DeltaTime, ELevelTick TickType, ENamedThreads::Type CurrentThread, const FGraphEventRef& MyCompletionGraphEvent)
{
	if (Owner && TickType != LEVELTICK_ViewportsOnly) Owner->GameTick(DeltaTime);
}

bool UYRWorldSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UYRWorldSubsystem::Deinitialize()
{
	UnhookPawn();
	if (TickFn.IsTickFunctionRegistered()) TickFn.UnRegisterTickFunction();
	if (Hum) Hum->Stop();
	Director.Reset();
	Super::Deinitialize();
}

void UYRWorldSubsystem::Begin()
{
	if (Director) return;
	UWorld* W = GetWorld();
	const UYRSettings& Cfg = UYRSettings::Get();
	Seed = Cfg.Seed;
	AYRRegionActor::bUseLumenProxies = Cfg.bUseLumen; // the hidden cube proxies only feed Lumen
	const double T0 = FPlatformTime::Seconds();
	Level = yr::Level0();
	if (!yr::BuildStartingWorld(World, static_cast<uint32>(Seed), Start))
		UE_LOG(LogYRWorld, Error, TEXT("Starting world failed to build (seed %d)"), Seed);
	WorldBuildMs = static_cast<float>(Ms(T0));
	UE_LOG(LogYRWorld, Log, TEXT("Level 0 logical world built in %.1f ms (seed %d, %d passages)"), WorldBuildMs, Seed, static_cast<int32>(World.PassageIds().size()));
	MakeDirector(static_cast<uint32>(Seed) ^ 0xA5A5u);

	Library = NewObject<UYRMaterialLibrary>(this);
	Library->Load();

	// the outer shell: built once, never rebuilt
	FActorSpawnParameters P;
	P.Name = MakeUniqueObjectName(W->PersistentLevel, AActor::StaticClass(), TEXT("YRShell"));
	Shell = W->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, P);
	if (Shell)
	{
		USceneComponent* Root = NewObject<USceneComponent>(Shell, TEXT("Root"));
		Shell->SetRootComponent(Root);
		Root->RegisterComponent();
		const yr::mesh::Piece Piece = yr::mesh::BuildShell(World);
		UProceduralMeshComponent* M = NewObject<UProceduralMeshComponent>(Shell, TEXT("Walls"));
		M->SetupAttachment(Root);
		M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		M->RegisterComponent();
		for (int32 S = 0; S < yr::mesh::kSurfaces; ++S)
		{
			const yr::mesh::Buffer B = yr::mesh::EngineFrame(Piece.surf[static_cast<size_t>(S)]);
			if (B.Empty()) continue;
			TArray<FVector> V, N;
			TArray<FVector2D> UV;
			TArray<int32> I;
			for (size_t K = 0; K < B.Verts(); ++K)
			{
				V.Add(FVector(B.pos[K * 3], B.pos[K * 3 + 1], B.pos[K * 3 + 2]));
				N.Add(FVector(B.nrm[K * 3], B.nrm[K * 3 + 1], B.nrm[K * 3 + 2]));
				UV.Add(FVector2D(B.uv0[K * 2], B.uv0[K * 2 + 1]));
			}
			for (uint32 X : B.idx) I.Add(static_cast<int32>(X));
			if (UYRSettings::Get().bFlipWinding)
				for (int32 K = 0; K + 2 < I.Num(); K += 3) Swap(I[K + 1], I[K + 2]);
			M->CreateMeshSection_LinearColor(S, V, I, N, UV, TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
			M->SetMaterial(S, Library->Get(static_cast<yr::mesh::Surface>(S)));
		}
		UYRCollisionSet* C = NewObject<UYRCollisionSet>(Shell, TEXT("Collision"));
		C->SetupAttachment(Root);
		C->RegisterComponent();
		C->SetBoxes(Piece.collision);
	}

	P.Name = MakeUniqueObjectName(W->PersistentLevel, AYRLightRig::StaticClass(), TEXT("YRLightRig"));
	Rig = W->SpawnActor<AYRLightRig>(AYRLightRig::StaticClass(), FTransform::Identity, P);
	if (Rig) Rig->CreatePool(Cfg.LightBudget, Cfg.ShadowedLights, Cfg.LightRadiusCm);
	LightField = yr::LightField(Cfg.LightRadiusCm / YRConv::M);
	if (Rig) Rig->CreateAmbient(Cfg.AmbientLux);

	SetupPostProcess();
	if (USoundBase* Loop = Library->HumLoop())
	{
		Hum = UGameplayStatics::CreateSound2D(this, Loop, 0.5f, 1.f, 0.f, nullptr, true, false);
		if (Hum) Hum->Play();
	}

	TickFn.Owner = this;
	TickFn.bCanEverTick = true;
	TickFn.bStartWithTickEnabled = true;
	TickFn.TickGroup = TG_PrePhysics;
	TickFn.bTickEvenWhenPaused = false;
	TickFn.RegisterTickFunction(W->PersistentLevel);
}

void UYRWorldSubsystem::MakeDirector(uint32 DirectorSeed)
{
	// generation slices measured at about 0.1-3 ms each (core tests, CPU): about one per ms of budget
	yr::DirectorConfig Cfg;
	Cfg.stepsPerUpdate = FMath::Clamp(FMath::FloorToInt(UYRSettings::Get().GenerationBudgetMs), 1, 8);
	Director = MakeUnique<yr::Director>(World, DirectorSeed, Cfg);
	// a commit replaces regions nobody can see: rebuild their actors in the same frame
	Director->onCommit = [this](const std::vector<int>& Regs) { for (int R : Regs) if (Regions.Contains(R)) Rebuild(R); };
}

void UYRWorldSubsystem::SetupPostProcess()
{
	// an ordinary old interior: fixed exposure (no eye-adaptation pumping), little bloom, no vignette,
	// no fog: depth comes from the architecture and the uneven light
	APostProcessVolume* V = GetWorld()->SpawnActor<APostProcessVolume>();
	if (!V) return;
	V->bUnbound = true;
	FPostProcessSettings& S = V->Settings;
	const float Ev = UYRSettings::Get().ExposureEV100;
	S.bOverride_AutoExposureMethod = true; S.AutoExposureMethod = AEM_Histogram;
	S.bOverride_AutoExposureMinBrightness = true; S.AutoExposureMinBrightness = Ev;
	S.bOverride_AutoExposureMaxBrightness = true; S.AutoExposureMaxBrightness = Ev;
	S.bOverride_AutoExposureBias = true; S.AutoExposureBias = 0.f;
	S.bOverride_BloomIntensity = true; S.BloomIntensity = 0.2f;
	S.bOverride_VignetteIntensity = true; S.VignetteIntensity = 0.f;
	S.bOverride_SceneFringeIntensity = true; S.SceneFringeIntensity = 0.f;
	S.bOverride_MotionBlurAmount = true; S.MotionBlurAmount = 0.f;
	// These overrides win over the project's renderer settings, so they decide whether Lumen runs.
	const bool bLumen = UYRSettings::Get().bUseLumen;
	S.bOverride_DynamicGlobalIlluminationMethod = true;
	S.DynamicGlobalIlluminationMethod = bLumen ? EDynamicGlobalIlluminationMethod::Lumen : EDynamicGlobalIlluminationMethod::None;
	// no screen-space stand-in: wallpaper, carpet and tiles are too rough to show reflections
	S.bOverride_ReflectionMethod = true;
	S.ReflectionMethod = bLumen ? EReflectionMethod::Lumen : EReflectionMethod::None;
	if (!bLumen)
	{
		// screen-space AO darkens indirect light only, and there is none here: skip the pass
		S.bOverride_AmbientOcclusionIntensity = true;
		S.AmbientOcclusionIntensity = 0.f;
	}
	S.bOverride_WhiteTemp = true; S.WhiteTemp = 5400.f; // keeps the troffers slightly warm on camera
}

void UYRWorldSubsystem::PrepareArea(const FVector& Where)
{
	Begin();
	double X, Z;
	YRConv::FromUE(Where, X, Z);
	const int Here = World.RegionAt(X, Z);
	const double Radius = UYRSettings::Get().PrepareRadiusM;
	for (const yr::RegionState& R : World.regions)
		if (R.index == Here || yr::PointGap(R.rect, X, Z) < Radius)
		{
			const TObjectPtr<AYRRegionActor>* Found = Regions.Find(R.index);
			if (!Found || !*Found || (*Found)->GetBuiltVersion() != R.version) Rebuild(R.index);
		}
	UpdateEdges();
	LastSafePos = Where;
	bHaveSafePos = true;
}

FVector UYRWorldSubsystem::StartLocation() const { return YRConv::ToUE(Start.x, Start.z, 0.0) + FVector(0, 0, 100); }
FRotator UYRWorldSubsystem::StartRotation() const { return FRotator(0.f, static_cast<float>(YRConv::YawToUE(Start.yaw)), 0.f); }

void UYRWorldSubsystem::UnhookPawn()
{
	if (APawn* Old = HookedPawn.Get())
	{
		Old->PrimaryActorTick.RemovePrerequisite(this, TickFn);
		if (ACharacter* Ch = Cast<ACharacter>(Old); Ch && Ch->GetCharacterMovement())
			Ch->GetCharacterMovement()->PrimaryComponentTick.RemovePrerequisite(this, TickFn);
	}
	HookedPawn = nullptr;
}

APawn* UYRWorldSubsystem::Player() const
{
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	return PC ? PC->GetPawn() : nullptr;
}

void UYRWorldSubsystem::HookPawn(APawn* Pawn)
{
	if (HookedPawn.Get() == Pawn) return;
	UnhookPawn();
	// seams, rebuilds and collision are settled before the player moves in the same frame
	Pawn->PrimaryActorTick.AddPrerequisite(this, TickFn);
	if (ACharacter* Ch = Cast<ACharacter>(Pawn); Ch && Ch->GetCharacterMovement())
		Ch->GetCharacterMovement()->PrimaryComponentTick.AddPrerequisite(this, TickFn);
	HookedPawn = Pawn;
}

void UYRWorldSubsystem::GameTick(float DeltaSeconds)
{
	APawn* Pawn = Player();
	if (!Pawn || !Director) return;
	HookPawn(Pawn);
	HandleSeams(Pawn);
	GuardFall(Pawn);

	// the viewpoint is read after any seam or recovery teleport, so the director never judges
	// visibility from where the player was a moment ago
	const APlayerController* PC = Cast<APlayerController>(Pawn->GetController());
	FVector Eye = Pawn->GetActorLocation() + FVector(0, 0, Pawn->BaseEyeHeight);
	FRotator View = Pawn->GetActorRotation();
	if (PC) PC->GetPlayerViewPoint(Eye, View);

	// director: observe, decide, generate a slice, commit what nobody can see
	const double T0 = FPlatformTime::Seconds();
	yr::Camera2D Cam;
	YRConv::FromUE(Eye, Cam.x, Cam.z);
	Cam.yaw = YRConv::YawFromUE(View.Yaw);
	float HFov = 90.f;
	if (PC && PC->PlayerCameraManager) HFov = PC->PlayerCameraManager->GetFOVAngle();
	Cam.hfov = FMath::DegreesToRadians(HFov);
	Director->Update(DeltaSeconds, Cam, Pawn->GetVelocity().Size2D() > 20.0);
	LastDirectorMs = static_cast<float>(Ms(T0));

	for (auto& KV : Regions)
		if (KV.Value && World.Region(KV.Key).hasMotion) KV.Value->UpdateMotion(World.Region(KV.Key));

	const double T1 = FPlatformTime::Seconds();
	Stream();
	LastStreamingMs = static_cast<float>(Ms(T1));

	HandleEvents();

	const double T2 = FPlatformTime::Seconds();
	UpdateLights(Cam, DeltaSeconds);
	LastLightingMs = static_cast<float>(Ms(T2));
}

void UYRWorldSubsystem::HandleSeams(APawn* Pawn)
{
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
			// the destination exists, with collision, before the player arrives
			int Owner = -1;
			World.FindPassage(To, &Owner);
			if (Owner >= 0)
			{
				const TObjectPtr<AYRRegionActor>* Found = Regions.Find(Owner);
				if (!Found || !*Found || (*Found)->GetBuiltVersion() != World.Region(Owner).version) Rebuild(Owner);
				UpdateEdges();
			}
			Pawn->SetActorLocation(Target, false, nullptr, ETeleportType::TeleportPhysics);
			if (C) C->SetControlRotation(FRotator(Ctrl.Pitch, static_cast<float>(NewYaw), Ctrl.Roll));
			if (ACharacter* Ch = Cast<ACharacter>(Pawn); Ch && Ch->GetCharacterMovement())
				Ch->GetCharacterMovement()->Velocity = FRotator(0.f, static_cast<float>(NewYaw - OldYaw), 0.f).RotateVector(Ch->GetCharacterMovement()->Velocity);
			++SeamCrossings;
			UE_LOG(LogYRWorld, Verbose, TEXT("seam %s -> %s"), UTF8_TO_TCHAR(From.c_str()), UTF8_TO_TCHAR(To.c_str()));
			LastPlayerPos = Target;
			LightTimer = 1.0; // the lights follow in this same frame
			return;
		}
	}
	LastPlayerPos = Now;
	bHavePos = true;
}

void UYRWorldSubsystem::GuardFall(APawn* Pawn)
{
	ACharacter* Ch = Cast<ACharacter>(Pawn);
	const FVector Now = Pawn->GetActorLocation();
	if (Now.Z < kFallLimitCm && bHaveSafePos)
	{
		// should not happen (region collision exists as soon as a region is built); recover anyway
		++FallRecoveries;
		UE_LOG(LogYRWorld, Warning, TEXT("Player fell out of the world at %s; returned to %s (recovery %d)"), *Now.ToString(), *LastSafePos.ToString(), FallRecoveries);
		PrepareArea(LastSafePos);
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

void UYRWorldSubsystem::Stream()
{
	Residency = yr::ComputeResidency(World, Director->obs.playerRegion, Director->obs.x, Director->obs.z, Director->visible, Director->graphDist);
	// seam destinations of resident passages are resident too (nothing to load when crossing)
	for (const auto& Link : World.topology.Links())
	{
		int A = -1, B = -1;
		World.FindPassage(Link.first, &A);
		World.FindPassage(Link.second, &B);
		if (A < 0 || B < 0) continue;
		if (Residency[static_cast<size_t>(A)] != yr::Residency::Dormant && Residency[static_cast<size_t>(B)] == yr::Residency::Dormant) Residency[static_cast<size_t>(B)] = yr::Residency::Preload;
		if (Residency[static_cast<size_t>(B)] != yr::Residency::Dormant && Residency[static_cast<size_t>(A)] == yr::Residency::Dormant) Residency[static_cast<size_t>(A)] = yr::Residency::Preload;
	}
	// build in priority order, a few per frame; release dormant ones
	const int32 Budget = UYRSettings::Get().BuildsPerFrame;
	int32 Built = 0;
	for (yr::Residency Want : {yr::Residency::Active, yr::Residency::Visible, yr::Residency::Preload})
		for (size_t K = 0; K < Residency.size() && Built < Budget; ++K)
		{
			if (Residency[K] != Want) continue;
			const int32 R = static_cast<int32>(K);
			const TObjectPtr<AYRRegionActor>* Found = Regions.Find(R);
			if (!Found || !*Found || (*Found)->GetBuiltVersion() != World.Region(R).version)
			{
				Rebuild(R);
				++Built;
			}
		}
	TArray<int32> Out;
	for (auto& KV : Regions) if (Residency[static_cast<size_t>(KV.Key)] == yr::Residency::Dormant) Out.Add(KV.Key);
	for (int32 R : Out) Release(R);
	UpdateEdges();
}

void UYRWorldSubsystem::UpdateEdges()
{
	// Each region draws its west and north boundary lines; its east and south ones are drawn by the
	// neighbours. Where a neighbour is not built, the region shows its stand-in for those walls.
	for (auto& KV : Regions)
	{
		AYRRegionActor* A = KV.Value;
		if (!A) continue;
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const int32 Owner = yr::EdgeOwner(World, KV.Key, Side);
			if (Owner < 0) continue;
			const TObjectPtr<AYRRegionActor>* Found = Regions.Find(Owner);
			const bool bOwnerBuilt = Found && *Found;
			if (!bOwnerBuilt)
			{
				if (A->EdgeStale(World, Side)) A->BuildEdge(World, Side);
				A->SetEdgeActive(Side, true);
			}
			else A->SetEdgeActive(Side, false);
		}
	}
}

void UYRWorldSubsystem::Rebuild(int32 R)
{
	const double T0 = FPlatformTime::Seconds();
	TObjectPtr<AYRRegionActor>* Found = Regions.Find(R);
	AYRRegionActor* A = Found ? Found->Get() : nullptr;
	if (!A)
	{
		if (Pool.Num()) A = Pool.Pop();
		else
		{
			FActorSpawnParameters P;
			P.Name = MakeUniqueObjectName(GetWorld()->PersistentLevel, AYRRegionActor::StaticClass(), TEXT("YRRegion"));
			A = GetWorld()->SpawnActor<AYRRegionActor>(AYRRegionActor::StaticClass(), FTransform::Identity, P);
		}
		if (!A) return;
		A->SetActorHiddenInGame(false);
		A->SetActorEnableCollision(true);
		Regions.Add(R, A);
	}
#if WITH_EDITOR
	A->SetActorLabel(FString::Printf(TEXT("Region_%02d"), R));
#endif
	A->Build(World, R, Library);
	A->SetFixtureBrightness(FixtureBrightness(R));
	++Builds;
	LastBuildMs = static_cast<float>(Ms(T0));
}

void UYRWorldSubsystem::Release(int32 R)
{
	TObjectPtr<AYRRegionActor> A;
	if (!Regions.RemoveAndCopyValue(R, A) || !A) return;
	A->SetActorHiddenInGame(true);
	A->SetActorEnableCollision(false);
	A->Park();
	Pool.Add(A);
}

TArray<float> UYRWorldSubsystem::FixtureBrightness(int32 R) const
{
	TArray<float> Out;
	const std::vector<yr::Fixture> All = yr::AllFixtures(World.Region(R).content);
	const TPair<float, double>* S = Sag.Find(R);
	const float SagK = S && World.time < S->Value ? S->Key : 1.f;
	for (const yr::Fixture& F : All)
	{
		float B = F.off ? 0.f : FMath::Min(1.f, static_cast<float>(F.intensity)) * SagK;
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

void UYRWorldSubsystem::HandleEvents()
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
			else if (E.what == "sound" && Library->Flicker())
				// deliberately from the wrong side (the core mirrors it about the player)
				UGameplayStatics::PlaySoundAtLocation(this, Library->Flicker(), YRConv::ToUE(E.x, E.z, 1.5), 0.6f, 0.55f);
			break;
		case yr::EventType::Topology:
			if (Library->Flicker()) UGameplayStatics::PlaySound2D(this, Library->Flicker(), 0.2f);
			break;
		case yr::EventType::Commit:
		case yr::EventType::MotionStart:
		case yr::EventType::MotionEnd:
			for (int R : E.regions) DirtyFixtures.Add(R);
			// only troffers within reach of the change are worked out again; the rest keep their light
			LightField.Changed(World, E.regions);
			break;
		default: break;
		}
	}
}

void UYRWorldSubsystem::UpdateLights(const yr::Camera2D& Cam, float DeltaSeconds)
{
	const UYRSettings& Cfg = UYRSettings::Get();
	LightTimer += DeltaSeconds;
	// flickering and sagging troffers are refreshed every frame (lens colours only change when the
	// values do); the light pool four times a second
	for (auto& KV : Regions)
	{
		if (!KV.Value) continue;
		bool bAnimated = DirtyFixtures.Contains(KV.Key) || Sag.Contains(KV.Key);
		if (!bAnimated) for (const yr::Fixture& F : yr::AllFixtures(World.Region(KV.Key).content)) if (F.flicker >= 0 && !F.off) { bAnimated = true; break; }
		if (bAnimated) KV.Value->SetFixtureBrightness(FixtureBrightness(KV.Key));
	}
	DirtyFixtures.Reset();
	for (auto It = Sag.CreateIterator(); It; ++It) if (World.time > It->Value.Value) { DirtyFixtures.Add(It->Key); It.RemoveCurrent(); }

	// what each troffer lights, asked for by the last pool refresh: a few per frame (no spike on refresh)
	for (int32 N = 0; N < Cfg.LeakChecksPerFrame && PendingReach.Num() > 0; ++N)
	{
		const uint64 Key = PendingReach.Pop();
		if (Regions.Contains(yr::TrofferRegion(Key))) LightField.Get(World, Key);
	}
	// four times a second, or at once when the player has turned or moved past what the last sweep covers
	if (!Rig || (LightTimer < 0.25 && !LightField.NeedsLook(Cam.x, Cam.z, Cam.yaw))) return;
	LightTimer = 0;

	// candidates: lit troffers within 30 m whose light falls on floor in view (or in view after a
	// step or a small turn); those in plain sight rank ahead
	constexpr double kMaxDist = 30.0;
	LightField.Look(World, Cam.x, Cam.z, Cam.yaw, Cam.hfov, kMaxDist);
	TArray<yr::LightCandidate> Cands;
	struct FInfo { FVector Where; float Warmth; float Bright; bool bAlongX; };
	TMap<uint64, FInfo> Info;
	int32 NearLit = 0;
	TArray<TPair<double, uint64>> Unknown;
	for (auto& KV : Regions)
	{
		if (!KV.Value) continue;
		const TArray<float> Bright = FixtureBrightness(KV.Key);
		const std::vector<yr::Fixture> All = yr::AllFixtures(World.Region(KV.Key).content);
		for (int32 K = 0; K < static_cast<int32>(All.size()); ++K)
		{
			if (Bright[K] <= 0.01f) continue;
			const yr::Fixture& F = All[static_cast<size_t>(K)];
			const double D2 = (F.x - Cam.x) * (F.x - Cam.x) + (F.z - Cam.z) * (F.z - Cam.z);
			if (D2 < 8.0 * 8.0) ++NearLit;
			if (D2 > kMaxDist * kMaxDist) continue;
			yr::LightCandidate C;
			C.key = yr::TrofferKey(KV.Key, K);
			const yr::TrofferReach* Known = LightField.Find(C.key);
			if (!Known) Unknown.Add(TPair<double, uint64>(D2, C.key));
			// not worked out yet: judged by whether the troffer itself is in view
			if (Known ? !LightField.Lights(*Known) : !LightField.Seen(F.x, F.z)) continue;
			const bool bInSight = yr::LineOfSight(World.occ, Cam.x, Cam.z, F.x, F.z);
			C.rank = FMath::Sqrt(D2) * (bInSight ? 1.0 : 2.0);
			C.leakR = Known ? Known->leakR : -1.0; // unknown for now: only a shadowed light may show it
			Cands.Add(C);
			Info.Add(C.key, FInfo{YRConv::ToUE(F.x, F.z, yr::kCeil - 0.03), static_cast<float>(F.warmth), Bright[K], F.alongX});
		}
	}
	// the nearest are worked out first (PendingReach is taken from its end)
	Unknown.Sort([](const TPair<double, uint64>& A, const TPair<double, uint64>& B) { return A.Key > B.Key; });
	PendingReach.Reset();
	for (const TPair<double, uint64>& U : Unknown) PendingReach.Add(U.Value);
	std::vector<uint64_t> Prev(SlotFixture.GetData(), SlotFixture.GetData() + SlotFixture.Num());
	const std::vector<yr::LightSlot> Slots = yr::AssignLights(std::vector<yr::LightCandidate>(Cands.GetData(), Cands.GetData() + Cands.Num()),
		Rig->NumShadowed(), Rig->Num(), Cfg.LightRadiusCm / YRConv::M, Cfg.MinUnshadowedRadiusCm / YRConv::M, Prev);
	SlotFixture.SetNum(Rig->Num());
	for (int32 K = 0; K < Rig->Num(); ++K)
	{
		const yr::LightSlot& S = Slots[static_cast<size_t>(K)];
		SlotFixture[K] = S.key;
		const FInfo* I = S.key == yr::kNoFixture ? nullptr : Info.Find(S.key);
		if (!I)
		{
			Rig->SetLight(K, false, FVector::ZeroVector, 0, 0, FLinearColor::White, true);
			Rig->SetBounce(K, false, FVector::ZeroVector, 0, 0, FLinearColor::White, true);
			continue;
		}
		const FLinearColor Colour = FLinearColor::LerpUsingHSV(FLinearColor(1.f, 0.97f, 0.88f), FLinearColor(1.f, 0.90f, 0.72f), I->Warmth);
		Rig->SetLight(K, true, I->Where, static_cast<float>(S.radius * YRConv::M), Cfg.TrofferLumens * I->Bright, Colour, I->bAlongX);

		// floor bounce: unshadowed, so its reach across the ceiling is held to the leak-free radius
		// even when the troffer's own light is a shadowed one allowed past walls
		// (worked out now if need be: a guess here would show as the ceiling changing a moment later)
		const yr::TrofferReach* Reach = LightField.Get(World, S.key);
		const double PlanM = FMath::Min(S.radius, Reach ? Reach->leakR : 0.0);
		const double RiseM = yr::kCeil - Cfg.BounceHeightCm / YRConv::M;
		const double ReachCm = FMath::Sqrt(PlanM * PlanM + RiseM * RiseM) * YRConv::M;
		const FVector Low(I->Where.X, I->Where.Y, Cfg.BounceHeightCm);
		const FLinearColor Carpet = Colour * FLinearColor(1.f, 0.86f, 0.66f);
		Rig->SetBounce(K, Cfg.BounceFraction > 0.f, Low, static_cast<float>(ReachCm), Cfg.TrofferLumens * I->Bright * Cfg.BounceFraction, Carpet, I->bAlongX);
	}
	if (Hum) Hum->SetVolumeMultiplier(FMath::Clamp(NearLit / 10.f, 0.15f, 1.f) * 0.5f);
}

bool UYRWorldSubsystem::SaveToSlot(const FString& Slot)
{
	UYRSaveGame* S = Cast<UYRSaveGame>(UGameplayStatics::CreateSaveGameObject(UYRSaveGame::StaticClass()));
	if (!S) return false;
	S->Seed = Seed;
	S->Level = UTF8_TO_TCHAR(Level.id.c_str());
	S->WorldBlob = UTF8_TO_TCHAR(World.Serialize().c_str());
	if (APawn* P = Player()) { S->PlayerLocation = P->GetActorLocation(); S->PlayerRotation = P->GetControlRotation(); }
	return UGameplayStatics::SaveGameToSlot(S, Slot, 0);
}

bool UYRWorldSubsystem::LoadFromSlot(const FString& Slot)
{
	UYRSaveGame* S = Cast<UYRSaveGame>(UGameplayStatics::LoadGameFromSlot(Slot, 0));
	if (!S) return false;
	yr::World Loaded;
	if (!Loaded.Deserialize(TCHAR_TO_UTF8(*S->WorldBlob))) return false;
	// the director holds references into World: drop it before the world is replaced
	Director.Reset();
	World = MoveTemp(Loaded);
	Seed = static_cast<int32>(S->Seed);
	MakeDirector(static_cast<uint32>(S->Seed) ^ 0xA5A5u);
	TArray<int32> All;
	Regions.GetKeys(All);
	for (int32 R : All) Release(R);
	// per-world state that must not carry over into the loaded world
	Sag.Reset();
	DirtyFixtures.Reset();
	LightField.Reset();
	PendingReach.Reset();
	SlotFixture.Reset();
	Residency.clear();
	bHavePos = false;
	// the player's surroundings, with collision, before the player is moved there
	PrepareArea(S->PlayerLocation);
	if (APawn* P = Player())
	{
		if (ACharacter* Ch = Cast<ACharacter>(P))
		{
			Ch->UnCrouch();
			if (Ch->GetCharacterMovement()) Ch->GetCharacterMovement()->StopMovementImmediately();
		}
		P->SetActorLocation(S->PlayerLocation, false, nullptr, ETeleportType::TeleportPhysics);
		if (AController* C = P->GetController()) C->SetControlRotation(S->PlayerRotation);
		LastPlayerPos = S->PlayerLocation;
		bHavePos = true;
	}
	return true;
}

FString UYRWorldSubsystem::DebugText() const
{
	if (!Director) return FString();
	return FString::Printf(TEXT("%s\nbuilt %d (pool %d) | builds %d, last %.2f ms | seams %d | director %.2f ms  streaming %.2f ms  lights %.2f ms (%d on) | fall recoveries %d%s"),
		UTF8_TO_TCHAR(Director->DebugLine().c_str()), Regions.Num(), Pool.Num(), Builds, LastBuildMs, SeamCrossings, LastDirectorMs, LastStreamingMs, LastLightingMs,
		Rig ? Rig->NumOn() : 0, FallRecoveries, Library && !Library->IsComplete() ? TEXT(" | STAND-IN MATERIALS (run yr_setup.py)") : TEXT(""));
}
