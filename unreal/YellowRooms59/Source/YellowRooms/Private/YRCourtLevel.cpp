#include "YRCourtLevel.h"

#include "Camera/PlayerCameraManager.h"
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
#include "Mesh/YRCourtMesh.h"

DEFINE_LOG_CATEGORY_STATIC(LogYRCourt, Log, All);

namespace
{
	/** The curtain falls to behind one, and opens on the other side (s); from how far off a window is heard (m). */
	constexpr double kShutSeconds = 0.45, kDarkSeconds = 0.75, kOpenSeconds = 0.6, kHeardM = 4.2;
	yr::court::V3 Core(const FVector& V, double Scale) { return {V.X / Scale, V.Z / Scale, V.Y / Scale}; }
	const TCHAR* VoiceName(int32 Scene)
	{
		switch (static_cast<yr::court::Scene>(Scene))
		{
		case yr::court::Scene::Tunnel: return TEXT("S_YRPipeLoop");
		case yr::court::Scene::Inn: return TEXT("S_YRInnLoop");
		case yr::court::Scene::School: return TEXT("S_YRSchoolLoop");
		case yr::court::Scene::Mall: return TEXT("S_YRMallLoop");
		default: return TEXT("S_YRNightLoop");
		}
	}
}

void UYRCourtLevel::Take(const FYRMapPtr& InMap)
{
	Super::Take(InMap);
	Court = &In(InMap);
	Map = &Court->map;
	State = yr::court::Begin(*Court);
	StageOf.assign(Map->lamps.size(), -1);
	ChunksOf.assign(Court->yards.size(), std::vector<int>());
	for (size_t S = 0; S < Court->stages.size(); ++S)
	{
		const int Lamp = Court->stageLamp[S], Yard = Court->bays[static_cast<size_t>(Court->stages[S])].yard;
		if (Lamp < 0) continue;
		StageOf[static_cast<size_t>(Lamp)] = static_cast<int>(S);
		ChunksOf[static_cast<size_t>(Yard)].push_back(Map->ChunkOf(Map->lamps[static_cast<size_t>(Lamp)].shape));
	}
	const FYRPlanLighting& L = UYRSettings::Get().CourtLight;
	Style.Lumens = L.Lumens;
	Style.RadiusCm = L.RadiusCm;
	Style.BounceFraction = L.BounceFraction;
	Style.MinUnshadowedCm = L.MinUnshadowedRadiusCm;
	Style.AmbientLux = L.AmbientLux;
	Style.SightM = 75.0; // across the largest yard
	Style.HumVolume = 0.f;
	Style.RoomVolume = 0.6f;
	Style.WhiteTemp = 6500.f;
	Style.DropM = 0.06;
	Style.SourceCm = FVector2D(18.0, 18.0);
	Style.Cold = FLinearColor(0.93f, 1.f, 0.90f);
	Style.Warm = FLinearColor(1.f, 0.82f, 0.54f);
	Style.Floor = FLinearColor(1.f, 0.96f, 0.88f);
	Style.Ambient = FLinearColor(0.93f, 1.f, 0.93f);
	bOut = false;
	Climbing = -1;
}

TArray<int32> UYRCourtLevel::Pack(const yr::court::State& Now)
{
	// what each window shows, then how often each yard has changed
	TArray<int32> Out;
	for (const yr::court::Show& S : Now.shows) Out.Add((S.scene + 1) * (yr::court::kAll + 1) + S.marks);
	for (uint32_t N : Now.draws) Out.Add(static_cast<int32>(N));
	return Out;
}

bool UYRCourtLevel::Unpack(const yr::court::Level& Level, const TArray<int32>& From, yr::court::State& Out)
{
	yr::court::State Back = yr::court::Begin(Level);
	if (From.Num() != static_cast<int32>(Back.shows.size() + Back.draws.size())) return false;
	for (size_t S = 0; S < Back.shows.size(); ++S)
	{
		const int32 V = From[static_cast<int32>(S)];
		if (V < 0 || V >= (yr::court::kScenes + 1) * (yr::court::kAll + 1)) return false;
		Back.shows[S] = yr::court::Show{V / (yr::court::kAll + 1) - 1, V % (yr::court::kAll + 1)};
	}
	for (size_t Y = 0; Y < Back.draws.size(); ++Y) Back.draws[Y] = static_cast<uint32_t>(From[static_cast<int32>(Back.shows.size() + Y)]);
	if (Back.Right(Level) < 0) return false; // there must be a way out
	Out = Back;
	return true;
}

bool UYRCourtLevel::Restore(const UYRSaveGame& From)
{
	return From.MapPrint == static_cast<int64>(yr::court::Print(*Court)) && Unpack(*Court, From.Changed, State);
}

void UYRCourtLevel::Save(UYRSaveGame& Kept) const
{
	Kept.MapPrint = static_cast<int64>(yr::court::Print(*Court));
	Kept.Changed = Pack(State);
}

void UYRCourtLevel::Open(AYRLightRig* InRig, UYRMaterialLibrary* InLibrary, UAudioComponent* InHum, USoundAttenuation* InRange)
{
	Super::Open(InRig, InLibrary, InHum, InRange);
	NextNoise = Time + 40.0;
	const yr::court::Bay& Right = Court->bays[static_cast<size_t>(Court->stages[static_cast<size_t>(State.Right(*Court))])];
	UE_LOG(LogYRCourt, Log, TEXT("The way out is at (%.0f, %.0f) for now, in a yard %.0f m of walking away; %d yards, %d windows with something behind them, %d rooms"),
		Right.at.x * YRConv::M, Right.at.z * YRConv::M, Court->walk, static_cast<int32>(Court->yards.size()), static_cast<int32>(Court->stages.size()), Court->rooms);
}

void UYRCourtLevel::Close()
{
	if (Voice) { Voice->Stop(); Voice->DestroyComponent(); }
	Voice = nullptr;
	VoiceOf = -1;
	Loud = 0.f;
	for (auto& KV : Windows) if (KV.Value) KV.Value->Destroy();
	Windows.Reset();
	Stale.Reset();
	if (Climbing >= 0) Fade(0.f, 0.f, 0.01f, false); // left half-way through one
	Climbing = -1;
	Super::Close();
}

void UYRCourtLevel::Fade(float From, float To, float Seconds, bool bHold) const
{
	if (APlayerCameraManager* Eyes = UGameplayStatics::GetPlayerCameraManager(this, 0)) Eyes->StartCameraFade(From, To, Seconds, FLinearColor::Black, false, bHold);
}

void UYRCourtLevel::Tick(APawn* Pawn, const yr::Camera2D& Cam, float DeltaSeconds)
{
	Super::Tick(Pawn, Cam, DeltaSeconds);
	if (Climbing >= 0) Climbed += DeltaSeconds;
	else if (!bOut)
	{
		const std::vector<int> Changed = yr::court::Watch(*Court, State, Cam, DeltaSeconds);
		for (int Yard : Changed)
		{
			Stale.Add(Yard);
			const yr::plan::P2 At = Court->yards[static_cast<size_t>(Yard)].at;
			if (yr::plan::Length(At - yr::plan::P2{Cam.x, Cam.z}) < 30.0)
				if (USoundBase* Rings = Library->Find(TEXT("S_YRCourtRail"))) UGameplayStatics::PlaySoundAtLocation(this, Rings, YRConv::ToUE(At.x, At.z, 1.5), 0.5f, FMath::FRandRange(0.92f, 1.08f), 0.f, Range);
		}
		if (!Changed.empty()) PowerChanged(); // other windows are lit now
	}
	PoseWindows(Cam);
	Listen(Cam, DeltaSeconds);
}

bool UYRCourtLevel::IsUpAt(int32 Yard) const
{
	for (int Chunk : ChunksOf[static_cast<size_t>(Yard)]) if (IsUp(Chunk)) return true;
	return false;
}

void UYRCourtLevel::PoseWindows(const yr::Camera2D& Cam)
{
	// the nearest yard that wants it, one a frame: some three milliseconds
	int32 Next = -1;
	double Best = 1.0e9;
	for (int32 Yard = 0; Yard < static_cast<int32>(Court->yards.size()); ++Yard)
	{
		const bool bUp = IsUpAt(Yard);
		TObjectPtr<AYRPlanDoor>* Has = Windows.Find(Yard);
		if (!bUp)
		{
			if (Has && *Has) (*Has)->Destroy();
			Windows.Remove(Yard);
			continue;
		}
		if (Has && !Stale.Contains(Yard)) continue;
		const double Away = yr::plan::Length(Court->yards[static_cast<size_t>(Yard)].at - yr::plan::P2{Cam.x, Cam.z});
		if (Away < Best) { Best = Away; Next = Yard; }
	}
	if (Next < 0) return;
	TObjectPtr<AYRPlanDoor>& Shown = Windows.FindOrAdd(Next);
	if (!Shown)
	{
		FActorSpawnParameters P;
		P.Name = MakeUniqueObjectName(GetWorld()->PersistentLevel, AYRPlanDoor::StaticClass(), TEXT("YRWindows"));
		Shown = GetWorld()->SpawnActor<AYRPlanDoor>(AYRPlanDoor::StaticClass(), FTransform::Identity, P);
	}
	Stale.Remove(Next);
	if (!Shown) return;
	Shown->Furnish(Library);
	Shown->Fit(0, yr::mesh::BuildCourtScenes(*Court, State, Next));
}

void UYRCourtLevel::Listen(const yr::Camera2D& Cam, float DeltaSeconds)
{
	const yr::plan::P2 Here{Cam.x, Cam.z};
	int32 Near = -1;
	double Best = kHeardM;
	for (size_t S = 0; S < State.shows.size(); ++S)
	{
		if (State.shows[S].scene < 0) continue;
		const yr::court::Bay& B = Court->bays[static_cast<size_t>(Court->stages[S])];
		const yr::plan::P2 From = Here - B.at;
		const double Away = yr::plan::Length(From);
		if (Away < Best && yr::plan::Dot(From, B.n) > 0) { Best = Away; Near = static_cast<int32>(S); }
	}
	const int32 Scene = Near >= 0 ? State.shows[static_cast<size_t>(Near)].scene : -1;
	if (Scene != VoiceOf && Loud < 0.02f)
	{
		if (Voice) { Voice->Stop(); Voice->DestroyComponent(); }
		Voice = nullptr;
		VoiceOf = Scene;
		Loud = 0.f;
		if (Scene >= 0)
			if (USoundBase* Loop = Library->Find(VoiceName(Scene))) Voice = UGameplayStatics::SpawnSoundAtLocation(this, Loop, FVector::ZeroVector, FRotator::ZeroRotator, 0.01f, 1.f, 0.f, Range, nullptr, false);
	}
	const float To = Scene >= 0 && Scene == VoiceOf ? 0.7f * static_cast<float>(1.0 - Best / kHeardM) : 0.f;
	Loud += (To - Loud) * FMath::Min(1.f, DeltaSeconds * 3.f);
	if (!Voice) return;
	if (Near >= 0 && Scene == VoiceOf)
	{
		const yr::court::Bay& B = Court->bays[static_cast<size_t>(Court->stages[static_cast<size_t>(Near)])];
		const yr::plan::P2 At = B.at - B.n * 1.0;
		Voice->SetWorldLocation(YRConv::ToUE(At.x, At.z, 1.5));
	}
	Voice->SetVolumeMultiplier(FMath::Max(0.001f, Loud)); // at nought it would stop
}

void UYRCourtLevel::Noises(const yr::Camera2D& Cam)
{
	if (Time < NextNoise) return;
	NextNoise = Time + FMath::FRandRange(45.0, 110.0);
	Somewhere(Cam, 12.0, 24.0, 4.8, Library->Find(TEXT("S_YRCourtRail")), 0.3f); // further up somebody draws a curtain
}

FVector UYRCourtLevel::StartLocation() const { return YRConv::ToUE(Court->start.x, Court->start.z, 0.0) + FVector(0, 0, 100); }
FRotator UYRCourtLevel::StartRotation() const { return FRotator(0.f, static_cast<float>(YRConv::YawToUE(Court->start.yaw)), 0.f); }

yr::mesh::ChunkBuild UYRCourtLevel::BuildChunk(int32 Chunk) const { return yr::mesh::BuildCourtChunk(*Court, Chunk); }

float UYRCourtLevel::LampPower(int32 Lamp) const
{
	const int32 Stage = StageOf[static_cast<size_t>(Lamp)];
	if (Stage >= 0 && State.shows[static_cast<size_t>(Stage)].scene < 0) return 0.f; // its curtains are drawn
	return static_cast<float>(Map->lamps[static_cast<size_t>(Lamp)].power);
}

FVector2D UYRCourtLevel::LampSize(int32 Lamp) const
{
	return Map->lamps[static_cast<size_t>(Lamp)].side ? FVector2D(yr::court::kPaneW * YRConv::M, 180.0) : Style.SourceCm; // a curtain with a light behind it
}

FString UYRCourtLevel::AimHint(const FVector& Eye, const FVector& Look) const
{
	return Climbing < 0 && !bOut && yr::court::AimedAt(*Court, State, Core(Eye, YRConv::M), Core(Look, 1.0)) >= 0 ? FString(TEXT("Left click / E: climb in")) : FString();
}

void UYRCourtLevel::Use(const FVector& Eye, const FVector& Look)
{
	if (Climbing >= 0 || bOut) return;
	const int32 Stage = yr::court::AimedAt(*Court, State, Core(Eye, YRConv::M), Core(Look, 1.0));
	if (Stage < 0) return;
	if (USoundBase* Sound = Library->Find(TEXT("S_YRCourtClimb"))) UGameplayStatics::PlaySound2D(this, Sound, 0.9f);
	if (Stage == State.Right(*Court)) { bOut = true; return; } // the world subsystem sees to the rest
	Climbing = Stage;
	Climbed = 0;
	Fade(0.f, 1.f, static_cast<float>(kShutSeconds), true);
}

bool UYRCourtLevel::TakesElsewhere(yr::plan::Pose& To)
{
	if (Climbing < 0 || Climbed < kDarkSeconds) return false;
	To = yr::court::Across(*Court, Climbing);
	Climbing = -1;
	Fade(1.f, 0.f, static_cast<float>(kOpenSeconds), false);
	return true;
}

FString UYRCourtLevel::DebugText() const
{
	const int32 Right = State.Right(*Court);
	const yr::court::Bay& B = Court->bays[static_cast<size_t>(Court->stages[static_cast<size_t>(Right)])];
	int32 OpenNow = 0;
	for (const yr::court::Show& S : State.shows) OpenNow += S.scene >= 0;
	return FString::Printf(TEXT("level13 seed %u | the way out (%.0f, %.0f) for now | %d windows open of %d | yards shown %d\n"), Court->seed,
		B.at.x * YRConv::M, B.at.z * YRConv::M, OpenNow, static_cast<int32>(State.shows.size()), Windows.Num()) + Super::DebugText();
}
