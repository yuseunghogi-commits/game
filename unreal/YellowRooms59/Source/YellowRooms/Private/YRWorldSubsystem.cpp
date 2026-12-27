#include "YRWorldSubsystem.h"

#include "Async/Async.h"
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
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "YRCollisionSet.h"
#include "YRConvert.h"
#include "YRAcoustics.h"
#include "YRCreatures.h"
#include "YRLightRig.h"
#include "YRMaterialLibrary.h"
#include "YRPlayerController.h"
#include "YRRegionActor.h"
#include "YRSaveGame.h"
#include "YRSeamCorridor.h"
#include "YRSettings.h"
#include "YRUpload.h"
#include "Core/YRCourt.h"
#include "Core/YRLightField.h"
#include "Core/YRLighting.h"
#include "Core/YRPassage.h"
#include "Core/YRSeam.h"
#include "Core/YRTube.h"
#include "Mesh/YRRegionMesh.h"

#include <string>

DEFINE_LOG_CATEGORY_STATIC(LogYRWorld, Log, All);

namespace
{
	/** Below this the player has fallen out of the world (the deepest hole floor is at -160 cm). */
	constexpr double kFallLimitCm = -300.0;
	/** Through the way out: how long the picture takes to go dark, and how long until the next place. */
	constexpr float kFadeSeconds = 1.2f;
	constexpr double kLeaveSeconds = 1.8;
	/** The same into the mist, at the end of Level 0. */
	constexpr float kMistSeconds = 0.8f;
	constexpr double kMistLeave = 1.0;
	/** Caught by something: how long the picture takes to go, how long it stays dark, and how long it takes to come back. */
	constexpr float kOutSeconds = 0.35f, kWakeSeconds = 2.6f;
	constexpr double kOutFor = 4.2;
	const FLinearColor kPale(0.42f, 0.52f, 0.58f);
	/** Level 0.5 takes some seconds to lay out: it is asked for this far from the way there (m). */
	constexpr double kSeamAskM = 45.0, kSeamWakeM = 26.0;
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
	if (RoomTone) RoomTone->Stop();
	if (Acoustics) Acoustics->Close();
	if (Creatures) Creatures->Close();
	Director.Reset();
	if (NextMap.IsValid()) NextMap.Wait(); // it must not outlive the module
	Super::Deinitialize();
}

void UYRWorldSubsystem::Begin()
{
	if (bBegun) return;
	bBegun = true;
	UWorld* W = GetWorld();
	const UYRSettings& Cfg = UYRSettings::Get();
	Seed = Cfg.Seed;
	Deeds.Init(-1, yr::court::kScenes);
	SetupPostProcess();
	TickFn.Owner = this;
	TickFn.bCanEverTick = true;
	TickFn.bStartWithTickEnabled = true;
	TickFn.TickGroup = TG_PrePhysics;
	TickFn.bTickEvenWhenPaused = false;
	TickFn.RegisterTickFunction(W->PersistentLevel);

	const double T0 = FPlatformTime::Seconds();
	const int32 Kind = static_cast<int32>(Cfg.StartLevel) - static_cast<int32>(EYRStartLevel::Level2);
	if (YRPlanKinds().IsValidIndex(Kind))
	{
		if (const FYRMapPtr Map = YRPlanKinds()[Kind].LayOut(static_cast<uint32>(Seed)))
		{
			EnterPlan(Kind, Map, Seed, nullptr);
			WorldBuildMs = static_cast<float>(Ms(T0));
			UE_LOG(LogYRWorld, Log, TEXT("%s laid out and built round its start in %.1f ms (seed %d)"), YRPlanKinds()[Kind].Id, WorldBuildMs, Seed);
			return;
		}
		UE_LOG(LogYRWorld, Error, TEXT("%s failed to build (seed %d): starting in Level 0"), YRPlanKinds()[Kind].Id, Seed);
	}
	const yr::LevelProfile& Chosen = Cfg.StartLevel == EYRStartLevel::Level1 ? yr::Level1() : yr::Level0();
	if (!yr::BuildStartingWorld(World, static_cast<uint32>(Seed), Start, Chosen))
		UE_LOG(LogYRWorld, Error, TEXT("Starting world failed to build (%s, seed %d)"), UTF8_TO_TCHAR(Chosen.id.c_str()), Seed);
	WorldBuildMs = static_cast<float>(Ms(T0));
	UE_LOG(LogYRWorld, Log, TEXT("%s logical world built in %.1f ms (seed %d, %d passages)"), UTF8_TO_TCHAR(Chosen.id.c_str()), WorldBuildMs, Seed, static_cast<int32>(World.PassageIds().size()));
	if (yr::HasExit(World))
	{
		// the building is the seed's, but its way out is somewhere else each time
		yr::ChooseExit(World, static_cast<uint32>(FMath::RandRange(0, 1 << 20)));
		const yr::ExitDoor Way = yr::ExitDoorOf(World);
		UE_LOG(LogYRWorld, Log, TEXT("The way out: region %d at (%.0f, %.0f), opens on %s"), World.exit.region, Way.x * YRConv::M, Way.z * YRConv::M, UTF8_TO_TCHAR(yr::ColumnText(yr::ExitCode(World)).c_str()));
	}
	else if (Chosen.layout == yr::Layout::Partitions)
	{
		yr::ChooseSeam(World, static_cast<uint32>(FMath::RandRange(0, 1 << 20)));
		const yr::SeamLine Way = yr::SeamOf(World);
		UE_LOG(LogYRWorld, Log, TEXT("The way out: at (%.0f, %.0f) in the outer wall, %.0f m from the start"), Way.x * YRConv::M, Way.z * YRConv::M, FMath::Sqrt(FMath::Square(Way.x - Start.x) + FMath::Square(Way.z - Start.z)));
	}
	MakeDirector(static_cast<uint32>(Seed) ^ 0xA5A5u);
	DressLevel();
}

void UYRWorldSubsystem::DressLevel()
{
	const UYRSettings& Cfg = UYRSettings::Get();
	if (!Place) Level = yr::LevelOf(World);
	const bool bHall = IsHall();
	Library = NewObject<UYRMaterialLibrary>(this);
	Library->Load(Level.layout);
	if (!Place) BuildShell();

	if (Rig) Rig->Destroy();
	FActorSpawnParameters P;
	P.Name = MakeUniqueObjectName(GetWorld()->PersistentLevel, AYRLightRig::StaticClass(), TEXT("YRLightRig"));
	Rig = GetWorld()->SpawnActor<AYRLightRig>(AYRLightRig::StaticClass(), FTransform::Identity, P);
	const float RadiusCm = Place ? Place->GetStyle().RadiusCm : bHall ? Cfg.TubeRadiusCm : Cfg.LightRadiusCm;
	if (Rig)
	{
		FYRRealLamps Real;
		Real.bOn = YRRealLight::Runs();
		Real.Gain = Place ? Place->GetStyle().RealGain : bHall ? Cfg.TubeRealGain : Cfg.TrofferRealGain;
		Real.Fill = Place ? Place->GetStyle().RealFill : bHall ? Cfg.TubeRealFill : Cfg.RealFill;
		Real.UpCm = Place ? static_cast<float>((Place->GetStyle().DropM + Place->GetStyle().RiseM) * YRConv::M) : 0.f;
		Rig->CreatePool(Place && Place->GetStyle().bOwnLight ? 0 : Real.bOn ? Cfg.RealLightBudget : Cfg.LightBudget, Cfg.ShadowedLights, RadiusCm,
			Place ? Place->GetStyle().SourceCm : bHall ? FVector2D(120.0, 8.0) : FVector2D(110.0, 50.0), Real);
		if (Place) Rig->CreateAmbient(Place->GetStyle().AmbientLux, Place->GetStyle().Ambient, true);
		else Rig->CreateAmbient(bHall ? Cfg.TubeAmbientLux : Cfg.AmbientLux, bHall ? FLinearColor(0.93f, 1.f, 0.94f) : FLinearColor(1.f, 0.93f, 0.78f));
	}
	LightField = yr::LightField(FMath::Min(11.0, (Rig ? Rig->ReachCm(RadiusCm) : RadiusCm) / YRConv::M));
	PendingReach.Reset();
	SlotFixture.Reset();
	// Level 0's troffers stay slightly warm on camera; Level 1's tubes are left as they are
	if (PostProcess)
	{
		FPostProcessSettings& S = PostProcess->Settings;
		S.WhiteTemp = Place ? Place->GetStyle().WhiteTemp : bHall ? 6500.f : YRRealLight::Runs() ? 4900.f : 5400.f; // yellow walls throw back yellow light: a camera is set to its room
		const float Stops = Place && YRRealLight::Runs() ? Place->GetStyle().RealStops : 0.f;
		S.AutoExposureMinBrightness = S.AutoExposureMaxBrightness = (Place && Place->GetStyle().ExposureEV100 > 0.f ? Place->GetStyle().ExposureEV100 : Cfg.ExposureEV100) + Stops;
	}

	for (UAudioComponent* Old : {Hum.Get(), RoomTone.Get()}) if (Old) Old->Stop();
	Hum = nullptr;
	RoomTone = nullptr;
	if (USoundBase* Loop = Library->HumLoop())
	{
		Hum = UGameplayStatics::CreateSound2D(this, Loop, 0.5f, 1.f, 0.f, nullptr, true, false);
		if (Hum) Hum->Play();
	}
	if (USoundBase* Loop = Library->RoomLoop())
	{
		RoomTone = UGameplayStatics::CreateSound2D(this, Loop, Place ? Place->GetStyle().RoomVolume : 0.7f, 1.f, 0.f, nullptr, true, false);
		if (RoomTone) RoomTone->Play();
	}
	if (!DripRange)
	{
		DripRange = NewObject<USoundAttenuation>(this);
		YRAcoustics::Shape(*DripRange, 200.f, 2400.f);
	}
	NextDrip = World.time + 8.0;
	if (!Acoustics) Acoustics = NewObject<UYRAcoustics>(this);
	Acoustics->Enter(Place ? PlaceKind == YRDriftKind() ? YRAcoustics::kDrift : PlaceKind + 2 : IsHall() ? 1 : 0, Library);
}

void UYRWorldSubsystem::BuildShell()
{
	// the outer shell and Level 0's way out through it: built once per world, never rebuilt
	if (Shell) Shell->Destroy();
	if (Seam) Seam->Destroy();
	Seam = nullptr;
	FActorSpawnParameters P;
	if (yr::HasSeam(World))
	{
		P.Name = MakeUniqueObjectName(GetWorld()->PersistentLevel, AYRSeamCorridor::StaticClass(), TEXT("YRSeam"));
		Seam = GetWorld()->SpawnActor<AYRSeamCorridor>(AYRSeamCorridor::StaticClass(), FTransform::Identity, P);
		if (Seam) Seam->Build(World, Library);
	}
	P.Name = MakeUniqueObjectName(GetWorld()->PersistentLevel, AActor::StaticClass(), TEXT("YRShell"));
	Shell = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, P);
	if (!Shell) return;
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
		const yr::mesh::Buffer& B = Piece.surf[static_cast<size_t>(S)];
		if (B.Empty()) continue;
		YRUpload::FSection Sec;
		YRUpload::ToSection(B, Sec);
		YRUpload::ShowSection(M, S, Sec, Library->Get(static_cast<yr::mesh::Surface>(S)));
	}
	UYRCollisionSet* Boxes = NewObject<UYRCollisionSet>(Shell, TEXT("Collision"));
	Boxes->SetupAttachment(Root);
	Boxes->RegisterComponent();
	Boxes->SetBoxes(Piece.collision);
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
	// an ordinary old interior as an ordinary camera sees it: fixed exposure (no eye-adaptation pumping), a little glow round
	// the lamps, corners a touch darker, the faint grain of a dim room. No colour fringes, no blur, no fog: depth comes from
	// the architecture and the uneven light
	APostProcessVolume* V = GetWorld()->SpawnActor<APostProcessVolume>();
	if (!V) return;
	PostProcess = V;
	V->bUnbound = true;
	FPostProcessSettings& S = V->Settings;
	const float Ev = UYRSettings::Get().ExposureEV100;
	S.bOverride_AutoExposureMethod = true; S.AutoExposureMethod = AEM_Histogram;
	S.bOverride_AutoExposureMinBrightness = true; S.AutoExposureMinBrightness = Ev;
	S.bOverride_AutoExposureMaxBrightness = true; S.AutoExposureMaxBrightness = Ev;
	S.bOverride_AutoExposureBias = true; S.AutoExposureBias = 0.f;
	S.bOverride_BloomIntensity = true; S.BloomIntensity = 0.3f;
	S.bOverride_VignetteIntensity = true; S.VignetteIntensity = 0.18f;
	S.bOverride_FilmGrainIntensity = true; S.FilmGrainIntensity = 0.12f;
	S.bOverride_SceneFringeIntensity = true; S.SceneFringeIntensity = 0.f;
	S.bOverride_MotionBlurAmount = true; S.MotionBlurAmount = 0.f;
	// These overrides win over the project's renderer settings, so they decide whether Lumen runs.
	const bool bLumen = YRRealLight::Runs();
	S.bOverride_DynamicGlobalIlluminationMethod = true;
	S.DynamicGlobalIlluminationMethod = bLumen ? EDynamicGlobalIlluminationMethod::Lumen : EDynamicGlobalIlluminationMethod::None;
	S.bOverride_ReflectionMethod = true;
	S.ReflectionMethod = bLumen ? EReflectionMethod::Lumen : EReflectionMethod::ScreenSpace; // the least there is: what is on the screen already
	if (bLumen)
	{
		// the lamps are small and the rooms many: more rays than Lumen usually spends
		S.bOverride_LumenFinalGatherQuality = true;
		S.LumenFinalGatherQuality = 2.f;
		S.bOverride_LumenReflectionQuality = true;
		S.LumenReflectionQuality = 2.f;
	}
	else
	{
		// screen-space AO darkens indirect light only, and there is none here: skip the pass
		S.bOverride_AmbientOcclusionIntensity = true;
		S.AmbientOcclusionIntensity = 0.f;
	}
	S.bOverride_WhiteTemp = true; // per level: DressLevel
}

void UYRWorldSubsystem::PrepareArea(const FVector& Where)
{
	Begin();
	LastSafePos = Where;
	bHaveSafePos = true;
	if (Place) { Place->Prepare(Where, 45.0); return; }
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
}

FVector UYRWorldSubsystem::StartLocation() const { return Place ? Place->StartLocation() : YRConv::ToUE(Start.x, Start.z, 0.0) + FVector(0, 0, 100); }
FRotator UYRWorldSubsystem::StartRotation() const { return Place ? Place->StartRotation() : FRotator(0.f, static_cast<float>(YRConv::YawToUE(Start.yaw)), 0.f); }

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
	if (!Pawn || !(Director || Place)) return;
	HookPawn(Pawn);
	if (!IsAfloat())
	{
		HandleSeams(Pawn);
		GuardFall(Pawn);
		TickSeam(Pawn);
	}
	else SetWalking(Pawn, false); // a new pawn would fall
	TickExit(Pawn, DeltaSeconds); // may put the player into another level: before anything looks around

	// the viewpoint is read after any seam or recovery teleport, so the director never judges
	// visibility from where the player was a moment ago
	const APlayerController* PC = Cast<APlayerController>(Pawn->GetController());
	FVector Eye = Pawn->GetActorLocation() + FVector(0, 0, Pawn->BaseEyeHeight);
	FRotator View = Pawn->GetActorRotation();
	if (PC) PC->GetPlayerViewPoint(Eye, View);

	yr::Camera2D Cam;
	YRConv::FromUE(Eye, Cam.x, Cam.z);
	Cam.yaw = YRConv::YawFromUE(View.Yaw);
	float HFov = 90.f;
	if (PC && PC->PlayerCameraManager) HFov = PC->PlayerCameraManager->GetFOVAngle();
	Cam.hfov = FMath::DegreesToRadians(HFov);
	if (SeamWay > 0) yr::IntoMap(Cam.x, Cam.z); // the director and the lamps only know what is inside the outer wall
	if (Place) Place->Tick(Pawn, Cam, DeltaSeconds);
	else TickRegions(Pawn, Cam, DeltaSeconds);
	TickCreatures(Pawn, Cam, DeltaSeconds);
	if (Acoustics && OutFor < 0) Acoustics->Tick(Pawn, Eye, Rig, Place && Place->IsWet(yr::plan::P2{Cam.x, Cam.z}), Place ? Place->StepAt(yr::plan::P2{Cam.x, Cam.z}) : nullptr, DeltaSeconds);
}

void UYRWorldSubsystem::TickCreatures(APawn* Pawn, const yr::Camera2D& Cam, float DeltaSeconds)
{
	const double T0 = FPlatformTime::Seconds();
	if (OutFor >= 0)
	{
		OutFor += DeltaSeconds;
		if (OutFor >= kOutFor) WakeUp(Pawn, Cam);
		else if (Creatures && OutFor < kOutSeconds) Creatures->Tick(Cam, 0.0, false, DeltaSeconds); // until it is dark they do not freeze
		return;
	}
	const int32 Number = Place ? PlaceKind == YRDriftKind() ? 0 : PlaceKind + 2 : IsHall() ? 1 : 0;
	const bool bAny = UYRSettings::Get().bCreatures && UYRCreatures::LivesIn(Number);
	if (!bAny) { if (Creatures) { Creatures->Close(); Creatures = nullptr; } LastCreaturesMs = 0; return; }
	if (ExitShow == EExitShow::Leaving) return; // through the way out: nothing follows
	if (!Creatures)
	{
		Creatures = NewObject<UYRCreatures>(this);
		Creatures->Open(Number, Place ? nullptr : &World, Place, Library, static_cast<uint32>(FMath::RandRange(0, 1 << 30)));
	}
	const ACharacter* Ch = Cast<ACharacter>(Pawn);
	Creatures->Tick(Cam, Pawn->GetVelocity().Size2D() / YRConv::M, Ch && Ch->bIsCrouched, DeltaSeconds);
	LastCreaturesMs = static_cast<float>(Ms(T0));
	if (Creatures->Caught()) { BlackOut(Pawn); return; }
	if (const FVector Push = Creatures->Push(); !Push.IsNearlyZero())
		if (UCharacterMovementComponent* M = Ch ? Ch->GetCharacterMovement() : nullptr) M->AddImpulse(Push * 420.0, true); // staggers half a metre
}

void UYRWorldSubsystem::BlackOut(APawn* Pawn)
{
	OutFor = 0;
	++TimesCaught;
	if (ACharacter* Ch = Cast<ACharacter>(Pawn); Ch && Ch->GetCharacterMovement()) Ch->GetCharacterMovement()->StopMovementImmediately();
	if (APlayerController* PC = Cast<APlayerController>(Pawn->GetController()))
	{
		PC->SetIgnoreMoveInput(true);
		PC->SetIgnoreLookInput(true);
		if (PC->PlayerCameraManager) PC->PlayerCameraManager->StartCameraFade(0.f, 1.f, kOutSeconds, FLinearColor::Black, false, true);
	}
	if (USoundBase* Dark = Library ? Library->Find(TEXT("S_YRBlackout")) : nullptr) UGameplayStatics::PlaySound2D(this, Dark, 0.8f);
}

void UYRWorldSubsystem::WakeUp(APawn* Pawn, const yr::Camera2D& Cam)
{
	yr::plan::Pose At;
	if (Creatures && Creatures->Wake(Cam, At)) PutPlayer(YRConv::ToUE(At.x, At.z, 1.0), FRotator(0.0, YRConv::YawToUE(At.yaw), 0.0));
	else PutPlayer(StartLocation(), StartRotation());
	if (Creatures) Creatures->Calm();
}

void UYRWorldSubsystem::TickRegions(APawn* Pawn, const yr::Camera2D& Cam, float DeltaSeconds)
{
	// director: observe, decide, generate a slice, commit what nobody can see
	const double T0 = FPlatformTime::Seconds();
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
		double Ax, Az, Bx, Bz;
		YRConv::FromUE(LastPlayerPos, Ax, Az);
		YRConv::FromUE(Now, Bx, Bz);
		const AController* C = Pawn->GetController();
		const double OldYaw = C ? C->GetControlRotation().Yaw : Pawn->GetActorRotation().Yaw;
		if (Place)
		{
			yr::plan::Pose B{Bx, Bz, YRConv::YawFromUE(OldYaw)};
			if (yr::plan::Pose To; Place->TakesElsewhere(To))
			{
				const FVector Target(To.x * YRConv::M, To.z * YRConv::M, Now.Z);
				Place->Prepare(Target, 6.0);
				Carry(Pawn, Target, OldYaw, YRConv::YawToUE(To.yaw));
				return;
			}
			if (Place->GetMap()->CrossFold({Ax, Az}, B) >= 0)
			{
				const FVector Target(B.x * YRConv::M, B.z * YRConv::M, Now.Z);
				Place->Prepare(Target, 6.0); // built already, as the fold came near, unless streaming fell behind
				Carry(Pawn, Target, OldYaw, YRConv::YawToUE(B.yaw));
				return;
			}
		}
		else
		{
			yr::Pose B;
			B.x = Bx;
			B.z = Bz;
			B.yaw = YRConv::YawFromUE(OldYaw);
			std::string From, To;
			if (Director->CrossSeams(Ax, Az, B, &From, &To))
			{
				// the destination exists, with collision, before the player arrives
				int Owner = -1;
				World.FindPassage(To, &Owner);
				if (Owner >= 0)
				{
					const TObjectPtr<AYRRegionActor>* Found = Regions.Find(Owner);
					if (!Found || !*Found || (*Found)->GetBuiltVersion() != World.Region(Owner).version) Rebuild(Owner);
					UpdateEdges();
				}
				UE_LOG(LogYRWorld, Verbose, TEXT("seam %s -> %s"), UTF8_TO_TCHAR(From.c_str()), UTF8_TO_TCHAR(To.c_str()));
				Carry(Pawn, FVector(B.x * YRConv::M, B.z * YRConv::M, Now.Z), OldYaw, YRConv::YawToUE(B.yaw));
				LightTimer = 1.0; // the lights follow in this same frame
				return;
			}
		}
	}
	LastPlayerPos = Now;
	bHavePos = true;
}

void UYRWorldSubsystem::Carry(APawn* Pawn, const FVector& To, double OldYaw, double NewYaw)
{
	Pawn->SetActorLocation(To, false, nullptr, ETeleportType::TeleportPhysics);
	if (AController* C = Pawn->GetController())
	{
		const FRotator Was = C->GetControlRotation();
		C->SetControlRotation(FRotator(Was.Pitch, NewYaw, Was.Roll));
	}
	if (ACharacter* Ch = Cast<ACharacter>(Pawn); Ch && Ch->GetCharacterMovement())
		Ch->GetCharacterMovement()->Velocity = FRotator(0.0, NewYaw - OldYaw, 0.0).RotateVector(Ch->GetCharacterMovement()->Velocity);
	++SeamCrossings;
	LastPlayerPos = To;
}

void UYRWorldSubsystem::SetWalking(APawn* Pawn, bool bWalking)
{
	ACharacter* Ch = Cast<ACharacter>(Pawn);
	UCharacterMovementComponent* M = Ch ? Ch->GetCharacterMovement() : nullptr;
	if (!M) return;
	if (Pawn->GetActorEnableCollision() != bWalking) Pawn->SetActorEnableCollision(bWalking);
	if (!bWalking) { if (M->MovementMode != MOVE_None) M->DisableMovement(); }
	else if (M->MovementMode == MOVE_None) M->SetMovementMode(MOVE_Walking);
}

void UYRWorldSubsystem::TickSeam(APawn* Pawn)
{
	double X, Z;
	YRConv::FromUE(Pawn->GetActorLocation(), X, Z);
	SeamWay = Place ? 0.0 : yr::SeamDepth(World, X, Z);
	if (ACharacter* Ch = Cast<ACharacter>(Pawn); Ch && Ch->GetCharacterMovement())
	{
		const float Weight = static_cast<float>(yr::SeamWeight(SeamWay));
		if (Ch->GetCharacterMovement()->GravityScale != Weight) Ch->GetCharacterMovement()->GravityScale = Weight;
	}
	if (Place || !yr::HasSeam(World)) return;
	const yr::SeamLine Way = yr::SeamOf(World);
	const double Away = SeamWay > 0 ? 0.0 : FMath::Sqrt(FMath::Square(Way.x - X) + FMath::Square(Way.z - Z));
	if (Seam) Seam->Wake(Away < kSeamWakeM);
	if (Away < kSeamAskM) AskForPlan(YRDriftKind());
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
	if (R == World.exit.region) PoseExit(true); // what was typed, or a door in the middle of opening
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

TArray<float> UYRWorldSubsystem::FullBrightness(int32 R) const
{
	TArray<float> Out;
	const std::vector<yr::Fixture> All = yr::AllFixtures(World.Region(R).content);
	const size_t OwnFixtures = World.Region(R).content.fixtures.size(); // the rest hang in passages
	for (const yr::Fixture& F : All)
	{
		const double Share = static_cast<size_t>(Out.Num()) < OwnFixtures ? 1.0 : Level.passageLight;
		Out.Add(F.off ? 0.f : FMath::Min(1.f, static_cast<float>(F.intensity * Share)));
	}
	return Out;
}

float UYRWorldSubsystem::LampShare(int32 R, int32 Fixture) const
{
	const TPair<float, double>* S = Sag.Find(R);
	return static_cast<float>(yr::LampNow(World, R, Fixture, World.time)) * (S && World.time < S->Value ? S->Key : 1.f);
}

TArray<float> UYRWorldSubsystem::FixtureBrightness(int32 R) const
{
	TArray<float> Out = FullBrightness(R);
	for (int32 K = 0; K < Out.Num(); ++K) if (Out[K] > 0.f) Out[K] *= LampShare(R, K);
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

void UYRWorldSubsystem::UpdateLamps(const yr::Camera2D& Cam)
{
	for (auto& KV : Regions)
	{
		if (!KV.Value || !(DirtyFixtures.Contains(KV.Key) || Sag.Contains(KV.Key) || yr::LampsVary(World, KV.Key))) continue;
		const TArray<float> Now = FixtureBrightness(KV.Key); // lens colours are only sent when a value changed
		if (IsHall() && Library->Flicker() && World.time >= NextStrike)
		{
			const std::vector<yr::Fixture> All = yr::AllFixtures(World.Region(KV.Key).content);
			for (int32 K = 0; K < Now.Num(); ++K)
			{
				const yr::Fixture& F = All[static_cast<size_t>(K)];
				if (Now[K] < 0.05f || KV.Value->ShownBrightness(K) > 0.02f || FMath::Square(F.x - Cam.x) + FMath::Square(F.z - Cam.z) > 11.0 * 11.0) continue;
				UGameplayStatics::PlaySoundAtLocation(this, Library->Flicker(), YRConv::ToUE(F.x, F.z, yr::mesh::LampHeight(World, KV.Key)), 0.35f, FMath::FRandRange(0.9f, 1.15f), 0.f, DripRange);
				NextStrike = World.time + 0.9; // with several lamps about, not a rattle
				break;
			}
		}
		KV.Value->SetFixtureBrightness(Now);
	}
	DirtyFixtures.Reset();
	for (auto It = Sag.CreateIterator(); It; ++It) if (World.time > It->Value.Value) { DirtyFixtures.Add(It->Key); It.RemoveCurrent(); }
	if (!Rig) return;
	for (int32 K = 0; K < SlotFixture.Num(); ++K)
		if (SlotFixture[K] != yr::kNoFixture) Rig->SetShare(K, LampShare(yr::TrofferRegion(SlotFixture[K]), yr::TrofferIndex(SlotFixture[K])));
}

void UYRWorldSubsystem::UpdateLights(const yr::Camera2D& Cam, float DeltaSeconds)
{
	const UYRSettings& Cfg = UYRSettings::Get();
	LightTimer += DeltaSeconds;
	// how the lamps burn is followed every frame; which of them the light pool stands for is chosen four
	// times a second
	UpdateLamps(Cam);

	// what each troffer lights, asked for by the last pool refresh: a few per frame (no spike on refresh)
	for (int32 N = 0; N < Cfg.LeakChecksPerFrame && PendingReach.Num() > 0; ++N)
	{
		const uint64 Key = PendingReach.Pop();
		if (Regions.Contains(yr::TrofferRegion(Key))) LightField.Get(World, Key);
	}
	// four times a second, or at once when the player has turned or moved past what the last sweep covers
	if (!Rig || (LightTimer < 0.25 && !LightField.NeedsLook(Cam.x, Cam.z, Cam.yaw))) return;
	LightTimer = 0;

	const bool bHall = IsHall();
	const float Lumens = bHall ? Cfg.TubeLumens : Cfg.TrofferLumens;
	const float BounceShare = bHall ? Cfg.TubeBounceFraction : Cfg.BounceFraction;
	const float RadiusCm = bHall ? Cfg.TubeRadiusCm : Cfg.LightRadiusCm;

	// candidates: lit troffers within 30 m (40 m down Level 1's long aisles) whose light falls on floor in view (or in view after a
	// step or a small turn); those in plain sight rank ahead
	const double MaxDist = bHall ? 40.0 : 30.0;
	LightField.Look(World, Cam.x, Cam.z, Cam.yaw, Cam.hfov, MaxDist);
	TArray<yr::LightCandidate> Cands;
	struct FInfo { FVector Where; float Warmth; float Bright; bool bAlongX; };
	TMap<uint64, FInfo> Info;
	int32 NearLit = 0;
	TArray<TPair<double, uint64>> Unknown;
	for (auto& KV : Regions)
	{
		if (!KV.Value) continue;
		const TArray<float> Bright = FullBrightness(KV.Key); // one that is dark for a moment keeps its light
		const double LampY = yr::mesh::LampHeight(World, KV.Key) - 0.03;
		const std::vector<yr::Fixture> All = yr::AllFixtures(World.Region(KV.Key).content);
		for (int32 K = 0; K < static_cast<int32>(All.size()); ++K)
		{
			if (Bright[K] <= 0.01f) continue;
			const yr::Fixture& F = All[static_cast<size_t>(K)];
			const double D2 = (F.x - Cam.x) * (F.x - Cam.x) + (F.z - Cam.z) * (F.z - Cam.z);
			if (D2 < 8.0 * 8.0 && LampShare(KV.Key, K) > 0.1f) ++NearLit; // heard while it burns
			if (D2 > MaxDist * MaxDist) continue;
			yr::LightCandidate C;
			C.key = yr::TrofferKey(KV.Key, K);
			const yr::TrofferReach* Known = LightField.Find(C.key);
			if (!Known) Unknown.Add(TPair<double, uint64>(D2, C.key));
			// not worked out yet: judged by whether the troffer itself is in view
			const bool bShows = Known ? LightField.Lights(*Known) : LightField.Seen(F.x, F.z);
			if (!bShows && !Rig->IsReal()) continue;
			const bool bInSight = yr::LineOfSight(World.occ, Cam.x, Cam.z, F.x, F.z);
			// real light comes round corners from the others too, for as many as there is room for
			C.rank = FMath::Sqrt(D2) * (bInSight ? 1.0 : 2.0) + (bShows ? 0.0 : 100.0);
			C.leakR = Known ? Known->leakR : -1.0; // unknown for now: only a shadowed light may show it
			Cands.Add(C);
			Info.Add(C.key, FInfo{YRConv::ToUE(F.x, F.z, LampY), static_cast<float>(F.warmth), Bright[K], F.alongX});
		}
	}
	// the nearest are worked out first (PendingReach is taken from its end)
	Unknown.Sort([](const TPair<double, uint64>& A, const TPair<double, uint64>& B) { return A.Key > B.Key; });
	PendingReach.Reset();
	for (const TPair<double, uint64>& U : Unknown) PendingReach.Add(U.Value);
	std::vector<uint64_t> Prev(SlotFixture.GetData(), SlotFixture.GetData() + SlotFixture.Num());
	const std::vector<yr::LightSlot> Slots = yr::AssignLights(std::vector<yr::LightCandidate>(Cands.GetData(), Cands.GetData() + Cands.Num()),
		Rig->NumShadowed(), Rig->Num(), RadiusCm / YRConv::M, Cfg.MinUnshadowedRadiusCm / YRConv::M, Prev);
	SlotFixture.SetNum(Rig->Num());
	for (int32 K = 0; K < Rig->Num(); ++K)
	{
		const yr::LightSlot& S = Slots[static_cast<size_t>(K)];
		SlotFixture[K] = S.key;
		if (S.key != yr::kNoFixture) Rig->SetShare(K, LampShare(yr::TrofferRegion(S.key), yr::TrofferIndex(S.key)));
		const FInfo* I = S.key == yr::kNoFixture ? nullptr : Info.Find(S.key);
		if (!I)
		{
			Rig->SetLight(K, false, FVector::ZeroVector, 0, 0, FLinearColor::White, 0.f);
			Rig->SetBounce(K, false, FVector::ZeroVector, 0, 0, 0, 0, FLinearColor::White);
			continue;
		}
		const FLinearColor Colour = bHall ? FLinearColor(0.93f, 1.f, 0.95f) : FLinearColor::LerpUsingHSV(FLinearColor(1.f, 0.97f, 0.88f), FLinearColor(1.f, 0.90f, 0.72f), I->Warmth);
		Rig->SetLight(K, true, I->Where, static_cast<float>(S.radius * YRConv::M), Lumens * I->Bright, Colour, I->bAlongX ? 0.f : 90.f);

		// floor bounce: unshadowed, so it is a cone that at no height leaves the leak-free radius,
		// even when the troffer's own light is a shadowed one allowed past walls
		// (worked out now if need be: a guess here would show as the ceiling changing a moment later)
		const yr::TrofferReach* Reach = LightField.Get(World, S.key);
		const yr::BounceCone Cone = Reach ? yr::BounceFor(*Reach, S.radius, Level.height - Cfg.BounceHeightCm / YRConv::M) : yr::BounceCone();
		const double Candela = Lumens * I->Bright * BounceShare * yr::kBounceCandelaPerLumen * AYRLightRig::RectLightGain;
		const FVector Low(I->Where.X, I->Where.Y, Cfg.BounceHeightCm);
		const FLinearColor Floor = Colour * (bHall ? FLinearColor(1.f, 0.97f, 0.90f) : FLinearColor(1.f, 0.86f, 0.66f)); // concrete or carpet
		Rig->SetBounce(K, Cone.On(), Low, static_cast<float>(FMath::RadiansToDegrees(Cone.inner)), static_cast<float>(FMath::RadiansToDegrees(Cone.outer)),
			static_cast<float>(Cone.reach * YRConv::M), static_cast<float>(Candela), Floor);
	}
	UpdateSound(NearLit);
}

void UYRWorldSubsystem::UpdateSound(int32 NearLit)
{
	// Level 0 is full of humming troffers; Level 1 has one tube here and there, heard only from close by
	if (Hum) Hum->SetVolumeMultiplier(IsHall() ? FMath::Clamp(NearLit / 3.f, 0.f, 1.f) * 0.12f : FMath::Clamp(NearLit / 10.f, 0.15f, 1.f) * 0.5f);
	if (!Library->Drip() || World.time < NextDrip) return;
	NextDrip = World.time + FMath::FRandRange(7.0, 24.0);
	// somewhere around the player, on the building's floor
	const double Angle = FMath::FRandRange(0.0, 2.0 * UE_DOUBLE_PI), Away = FMath::FRandRange(4.0, 16.0);
	const double X = Director->obs.x + Away * FMath::Cos(Angle), Z = Director->obs.z + Away * FMath::Sin(Angle);
	const int32 At = World.RegionAt(X, Z);
	if (At < 0 || World.Region(At).home == "service") return;
	UGameplayStatics::PlaySoundAtLocation(this, Library->Drip(), YRConv::ToUE(X, Z, 0.05), FMath::FRandRange(0.35f, 0.7f), FMath::FRandRange(0.85f, 1.15f), 0.f, DripRange);
}

int32 UYRWorldSubsystem::AimedKey() const
{
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (Place || !PC || !PC->GetPawn() || ExitShow != EExitShow::Still || !yr::HasExit(World) || World.exit.open) return yr::exitpad::kNone;
	FVector Eye;
	FRotator View;
	PC->GetPlayerViewPoint(Eye, View);
	const FVector Dir = View.Vector();
	// the core has height as y and the plan's second axis as z
	return yr::ExitAim(World, Eye.X / YRConv::M, Eye.Z / YRConv::M, Eye.Y / YRConv::M, Dir.X, Dir.Z, Dir.Y);
}

FString UYRWorldSubsystem::AimHint() const
{
	if (Place)
	{
		const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
		if (!PC || !PC->GetPawn() || ExitShow == EExitShow::Leaving) return FString();
		FVector Eye;
		FRotator View;
		PC->GetPlayerViewPoint(Eye, View);
		return Place->AimHint(Eye, View.Vector());
	}
	const int32 Key = AimedKey();
	if (Key == yr::exitpad::kNone) return FString();
	return FString::Printf(TEXT("Left click / E: press %s     Right click / Q: clear"), UTF8_TO_TCHAR(yr::KeyText(Key).c_str()));
}

void UYRWorldSubsystem::Use(bool bClear)
{
	if (!Place) { PressKeypad(bClear); return; }
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (bClear || !PC || !PC->GetPawn() || ExitShow == EExitShow::Leaving) return;
	FVector Eye;
	FRotator View;
	PC->GetPlayerViewPoint(Eye, View);
	Place->Use(Eye, View.Vector());
}

void UYRWorldSubsystem::PressKeypad(bool bClear)
{
	const int32 Aimed = AimedKey();
	if (Aimed == yr::exitpad::kNone) return;
	const int32 Key = bClear ? yr::exitpad::kClearKey : Aimed;
	const std::string Typed = World.exit.typed;
	const yr::PadReply Reply = yr::PressExitKey(World, Key);
	PressedKey = Key;
	PressedFor = 0;
	const yr::ExitDoor Way = yr::ExitDoorOf(World);
	const auto Play = [&](USoundBase* Sound, double Z, float Volume)
	{ if (Sound) UGameplayStatics::PlaySoundAtLocation(this, Sound, YRConv::ToUE(Way.x, Z, 1.2), Volume, 1.f, 0.f, DripRange); };
	switch (Reply)
	{
	case yr::PadReply::Open:
		ExitShow = EExitShow::Opening;
		ExitTime = 0;
		Tried = Typed;
		Play(Library->ExitOpen(), Way.z, 0.9f);
		Rebuild(World.exit.region); // the closed room behind it turns into a doorway; the leaf still fills it
		LightField.Changed(World, {World.exit.region});
		AskForPlan(0); // the door leads there
		break;
	case yr::PadReply::Wrong:
		ExitShow = EExitShow::Refusing;
		ExitTime = 0;
		Tried = Typed;
		Play(Library->ExitDenied(), Way.z - yr::exitpad::kOff, 0.7f);
		break;
	default:
		Play(Library->ExitKey(), Way.z - yr::exitpad::kOff, 0.6f);
		break;
	}
}

void UYRWorldSubsystem::PoseExit(bool bRebuilt)
{
	const TObjectPtr<AYRRegionActor>* Found = Regions.Find(World.exit.region);
	if (!Found || !*Found) return;
	const bool bRefusing = ExitShow == EExitShow::Refusing;
	const bool bRed = bRefusing && ExitTime < 1.6; // then it stays dead for as long as it takes no keys
	yr::mesh::PadLook Look;
	Look.typed = World.exit.open || bRed ? Tried : World.exit.typed;
	Look.pressed = PressedFor < 0.12 ? PressedKey : yr::exitpad::kNone;
	Look.aimed = AimedKey();
	Look.lamp = World.exit.open ? yr::mesh::PadLamp::Open : bRed ? yr::mesh::PadLamp::Wrong : bRefusing ? yr::mesh::PadLamp::Dead : yr::mesh::PadLamp::Locked;
	if (bRebuilt || Look.typed != ShownPad.typed || Look.pressed != ShownPad.pressed || Look.aimed != ShownPad.aimed || Look.lamp != ShownPad.lamp)
	{
		(*Found)->ShowPad(World, Look);
		ShownPad = Look;
	}
	(*Found)->SwingDoor(ExitShow == EExitShow::Opening ? yr::ExitSwing(ExitTime) : World.exit.open ? 1.0 : 0.0);
}

void UYRWorldSubsystem::TickExit(APawn* Pawn, float DeltaSeconds)
{
	const bool bSeam = !Place && yr::HasSeam(World), bPad = !Place && yr::HasExit(World);
	if (!Place && !bSeam && !bPad) return;
	ExitTime += DeltaSeconds;
	if (bPad)
	{
		PressedFor += DeltaSeconds;
		if (ExitShow == EExitShow::Refusing && ExitTime >= yr::ExitPause(World)) ExitShow = EExitShow::Still;
		if (ExitShow == EExitShow::Opening && ExitTime >= yr::kExitSwingTo) ExitShow = EExitShow::Still;
		PoseExit(false);
	}
	// Level 0 leads to 0.5, that to 1, that to 2 and so on; the last one back to the first of all
	const int32 NextKind = bSeam ? YRDriftKind() : bPad ? 0 : PlaceKind + 1 < YRDriftKind() ? PlaceKind + 1 : -1;
	if (Place && Place->IsWayOutOpen() && NextKind >= 0) AskForPlan(NextKind);

	APlayerController* PC = Cast<APlayerController>(Pawn->GetController());
	if (ExitShow != EExitShow::Leaving)
	{
		double X, Z;
		YRConv::FromUE(Pawn->GetActorLocation(), X, Z);
		if (!(Place ? Place->IsPastWayOut(Pawn->GetActorLocation()) : bSeam ? SeamWay > yr::seam::kPast : yr::PastExit(World, X, Z))) return;
		ExitShow = EExitShow::Leaving;
		ExitTime = 0;
		LeavingInto = bSeam ? kPale : FLinearColor::Black;
		if (PC && PC->PlayerCameraManager) PC->PlayerCameraManager->StartCameraFade(0.f, 1.f, bSeam ? kMistSeconds : kFadeSeconds, LeavingInto, false, true);
		return;
	}
	if (ExitTime < (bSeam ? kMistLeave : kLeaveSeconds)) return;
	const FString From = Place ? FString(YRPlanKinds()[PlaceKind].Name) : FString(bSeam ? TEXT("Level 0") : TEXT("Level 1"));
	const bool bFirst = PlaceKind == YRDriftKind(); // on to Level 1
	FYRMapPtr Map;
	if (NextKind >= 0)
	{
		AskForPlan(NextKind);
		if (!NextMap.IsReady()) return; // it stays dark until the next place is there
		Map = NextMap.Get();
		NextMap = TFuture<FYRMapPtr>();
	}
	const int32 Left = bSeam ? 0 : bPad ? 1 : bFirst ? -1 : PlaceKind + 2; // the number of the level left; 0.5 has no window
	if (Deeds.IsValidIndex(Left)) Deeds[Left] = Place ? Place->Deed() : 0;
	if (Map) EnterPlan(NextKind, Map, Seed, nullptr);
	else EnterRegions(bFirst ? yr::Level1() : yr::Level0());
	if (AYRPlayerController* YRPC = Cast<AYRPlayerController>(PC)) YRPC->Say(TEXT("You got out of ") + From, 6.0);
}

void UYRWorldSubsystem::EnterRegions(const yr::LevelProfile& Which)
{
	yr::World Next;
	yr::StartInfo There{};
	if (!yr::BuildStartingWorld(Next, static_cast<uint32>(Seed), There, Which))
		UE_LOG(LogYRWorld, Error, TEXT("Starting world failed to build after the way out (%s, seed %d)"), UTF8_TO_TCHAR(Which.id.c_str()), Seed);
	const uint32 Pick = static_cast<uint32>(FMath::RandRange(0, 1 << 20));
	if (yr::HasExit(Next)) yr::ChooseExit(Next, Pick);
	else yr::ChooseSeam(Next, Pick);
	Start = There;
	EnterWorld(MoveTemp(Next), Seed, YRConv::ToUE(There.x, There.z, 1.0), FRotator(0.0, YRConv::YawToUE(There.yaw), 0.0));
}

void UYRWorldSubsystem::AskForPlan(int32 Kind)
{
	if (NextMap.IsValid() && NextMapSeed == Seed && NextMapKind == Kind) return;
	if (NextMap.IsValid()) NextMap.Wait();
	NextMapSeed = Seed;
	NextMapKind = Kind;
	NextMap = Async(EAsyncExecution::Thread, [LayOut = YRPlanKinds()[Kind].LayOut, Wanted = static_cast<uint32>(Seed)]() { return LayOut(Wanted); });
}

bool UYRWorldSubsystem::SaveToSlot(const FString& Slot)
{
	UYRSaveGame* S = Cast<UYRSaveGame>(UGameplayStatics::CreateSaveGameObject(UYRSaveGame::StaticClass()));
	if (!S) return false;
	S->Seed = Seed;
	S->Level = UTF8_TO_TCHAR(Level.id.c_str());
	S->Deeds = Deeds;
	if (Place) Place->Save(*S);
	else S->WorldBlob = UTF8_TO_TCHAR(World.Serialize().c_str());
	if (APawn* P = Player()) { S->PlayerLocation = P->GetActorLocation(); S->PlayerRotation = P->GetControlRotation(); }
	return UGameplayStatics::SaveGameToSlot(S, Slot, 0);
}

bool UYRWorldSubsystem::LoadFromSlot(const FString& Slot)
{
	UYRSaveGame* S = Cast<UYRSaveGame>(UGameplayStatics::LoadGameFromSlot(Slot, 0));
	if (!S) return false;
	const auto Recall = [this, S]() { if (S->Deeds.Num() == yr::court::kScenes) Deeds = S->Deeds; else Deeds.Init(-1, yr::court::kScenes); };
	for (int32 Kind = 0; Kind < YRPlanKinds().Num(); ++Kind)
	{
		if (S->Level != YRPlanKinds()[Kind].Id) continue;
		const FYRMapPtr Map = Place && PlaceKind == Kind && Seed == static_cast<int32>(S->Seed) ? Place->GetHeld() : YRPlanKinds()[Kind].LayOut(static_cast<uint32>(S->Seed));
		if (!Map) return false;
		Recall();
		EnterPlan(Kind, Map, static_cast<int32>(S->Seed), S);
		return true;
	}
	yr::World Loaded;
	if (!Loaded.Deserialize(TCHAR_TO_UTF8(*S->WorldBlob))) return false;
	Recall();
	if (!yr::HasSeam(Loaded)) yr::ChooseSeam(Loaded, 0); // Level 0 saved before it had a way out
	EnterWorld(MoveTemp(Loaded), static_cast<int32>(S->Seed), S->PlayerLocation, S->PlayerRotation);
	return true;
}

void UYRWorldSubsystem::DropLevel(bool bKeepActors)
{
	// the director holds references into World: drop it before the world is replaced
	if (Creatures) Creatures->Close(); // so do they
	Creatures = nullptr;
	Director.Reset();
	TArray<int32> All;
	Regions.GetKeys(All);
	for (int32 R : All) Release(R);
	if (!bKeepActors)
	{
		for (AYRRegionActor* A : Pool) if (A) A->Destroy();
		Pool.Reset();
	}
	if (Place) Place->Close();
	Place = nullptr;
	PlaceKind = -1;
	// per-level state that must not carry over into the next
	Tried.clear();
	PressedKey = yr::exitpad::kNone;
	ShownPad = yr::mesh::PadLook();
	NextStrike = 0;
	Sag.Reset();
	DirtyFixtures.Reset();
	LightField.Reset();
	PendingReach.Reset();
	SlotFixture.Reset();
	Residency.clear();
	bHavePos = false;
}

void UYRWorldSubsystem::EnterWorld(yr::World&& Next, int32 NextSeed, const FVector& Where, const FRotator& Look)
{
	const bool bOtherLevel = Place || Next.level != World.level;
	DropLevel(!bOtherLevel);
	World = MoveTemp(Next);
	Seed = NextSeed;
	MakeDirector(static_cast<uint32>(Seed) ^ 0xA5A5u);
	if (bOtherLevel) DressLevel();
	else
	{
		if (Level.layout == yr::Layout::Partitions) BuildShell(); // its way out may lie somewhere else
		NextDrip = World.time + 8.0;
	}
	PutPlayer(Where, Look);
}

void UYRWorldSubsystem::EnterPlan(int32 Kind, const FYRMapPtr& Map, int32 NextSeed, const UYRSaveGame* Saved)
{
	const FYRPlanKind& What = YRPlanKinds()[Kind];
	DropLevel(false);
	World = yr::World();
	if (Shell) Shell->Destroy();
	Shell = nullptr;
	if (Seam) Seam->Destroy();
	Seam = nullptr;
	Seed = NextSeed;
	Level = yr::LevelProfile();
	Level.id = TCHAR_TO_UTF8(What.Id);
	Level.layout = What.Layout;
	UYRPlanLevel* Next = NewObject<UYRPlanLevel>(this, What.Class());
	Next->Take(Map);
	Next->Remember(Deeds);
	const bool bAsSaved = Saved && Next->Restore(*Saved);
	if (Saved && !bAsSaved) UE_LOG(LogYRWorld, Warning, TEXT("The save was made on another layout of %s: starting at its beginning"), What.Name);
	Place = Next;
	PlaceKind = Kind;
	DressLevel();
	Next->Open(Rig, Library, Hum, DripRange);
	PutPlayer(bAsSaved ? Saved->PlayerLocation : Next->StartLocation(), bAsSaved ? Saved->PlayerRotation : Next->StartRotation());
}

void UYRWorldSubsystem::PutPlayer(const FVector& Where, const FRotator& Look)
{
	const bool bOut = OutFor >= 0, bDark = ExitShow == EExitShow::Leaving;
	OutFor = -1;
	ExitShow = EExitShow::Still;
	ExitTime = 0;
	// the player's surroundings, with collision, before the player is moved there
	PrepareArea(Where);
	APawn* P = Player();
	if (!P) return;
	if (ACharacter* Ch = Cast<ACharacter>(P))
	{
		Ch->UnCrouch();
		if (Ch->GetCharacterMovement())
		{
			Ch->GetCharacterMovement()->StopMovementImmediately();
			Ch->GetCharacterMovement()->GravityScale = 1.f;
		}
	}
	SeamWay = 0;
	SetWalking(P, !IsAfloat());
	P->SetActorLocation(Where, false, nullptr, ETeleportType::TeleportPhysics);
	if (AController* C = P->GetController()) C->SetControlRotation(Look);
	if (IsAfloat()) Place->PosePlayer(P);
	LastPlayerPos = Where;
	bHavePos = true;
	APlayerController* PC = Cast<APlayerController>(P->GetController());
	if (bOut && PC)
	{
		PC->SetIgnoreMoveInput(false);
		PC->SetIgnoreLookInput(false);
	}
	if ((bDark || bOut) && PC && PC->PlayerCameraManager) PC->PlayerCameraManager->StartCameraFade(1.f, 0.f, bOut ? kWakeSeconds : kFadeSeconds, bOut ? FLinearColor::Black : LeavingInto);
}

FString UYRWorldSubsystem::DebugText() const
{
	const FString Lives = Creatures ? FString::Printf(TEXT("\n%s | %.2f ms | caught %d"), *Creatures->DebugText(), LastCreaturesMs, TimesCaught) : FString();
	const FString StandIn = FString(Library && !Library->IsComplete() ? TEXT(" | STAND-IN MATERIALS (run yr_setup.py)") : TEXT("")) + Lives;
	if (Place) return Place->DebugText() + FString::Printf(TEXT(" | folds %d | fall recoveries %d%s"), SeamCrossings, FallRecoveries, *StandIn);
	if (!Director) return FString();
	const yr::SeamLine Line = yr::SeamOf(World);
	const FString Way = yr::HasSeam(World) ? FString::Printf(TEXT("the way out (%.0f, %.0f), %.1f m into it | "), Line.x * YRConv::M, Line.z * YRConv::M, SeamWay) : FString();
	return FString::Printf(TEXT("%s\n%sbuilt %d (pool %d) | builds %d, last %.2f ms | seams %d | director %.2f ms  streaming %.2f ms  lights %.2f ms (%d on) | fall recoveries %d%s"),
		UTF8_TO_TCHAR(Director->DebugLine().c_str()), *Way, Regions.Num(), Pool.Num(), Builds, LastBuildMs, SeamCrossings, LastDirectorMs, LastStreamingMs, LastLightingMs,
		Rig ? Rig->NumOn() : 0, FallRecoveries, *StandIn);
}
