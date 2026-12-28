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
		static const TCHAR* Loops[yr::court::kScenes] = {TEXT("S_YRHumLoop"), TEXT("S_YRGarageLoop"), TEXT("S_YRPipeLoop"), TEXT("S_YRInnLoop"), TEXT("S_YRSchoolLoop"), TEXT("S_YRMallLoop"),
			TEXT("S_YRNightLoop"), TEXT("S_YRPoolLoop"), TEXT("S_YRStairLoop"), TEXT("S_YRSeaLoop"), TEXT("S_YRTrainLoop"), TEXT("S_YRAirportLoop"), TEXT("S_YRMuseumLoop")};
		return Loops[FMath::Clamp(Scene, 0, yr::court::kScenes - 1)];
	}
	/** What a window shows, as one number for a save, and how many there are. */
	constexpr int32 kShows = (yr::court::kScenes + 1) * (yr::court::kAll + 1) * yr::court::kHowMost;
	int32 NumberOf(const yr::court::Show& S) { return ((S.scene + 1) * (yr::court::kAll + 1) + S.marks) * yr::court::kHowMost + S.how; }
	yr::court::Show ShowOf(int32 V)
	{
		yr::court::Show S;
		S.how = V % yr::court::kHowMost;
		S.marks = V / yr::court::kHowMost % (yr::court::kAll + 1);
		S.scene = V / yr::court::kHowMost / (yr::court::kAll + 1) - 1;
		return S;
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
	Style.RealGain = L.RealGain;
	Style.RealFill = L.RealFill;
	Style.RealStops = L.RealStops;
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

void UYRCourtLevel::Remember(const TArray<int32>& Deeds)
{
	yr::court::Deeds Done;
	for (int32 K = 0; K < FMath::Min(Deeds.Num(), yr::court::kScenes); ++K) Done.how[static_cast<size_t>(K)] = Deeds[K];
	State = yr::court::Begin(*Court, Done);
}

TArray<int32> UYRCourtLevel::Pack(const yr::court::State& Now)
{
	// what the player had done before, whether anything has stirred, what each window shows, how often each yard has changed
	TArray<int32> Out;
	for (int How : Now.deeds.how) Out.Add(How);
	Out.Add(Now.stirred ? 1 : 0);
	for (const yr::court::Show& S : Now.shows) Out.Add(NumberOf(S));
	for (uint32_t N : Now.draws) Out.Add(static_cast<int32>(N));
	return Out;
}

bool UYRCourtLevel::Unpack(const yr::court::Level& Level, const TArray<int32>& From, yr::court::State& Out)
{
	constexpr int32 kBefore = yr::court::kScenes + 1;
	yr::court::Deeds Done;
	if (From.Num() < kBefore) return false;
	for (int32 K = 0; K < yr::court::kScenes; ++K) Done.how[static_cast<size_t>(K)] = From[K];
	yr::court::State Back = yr::court::Begin(Level, Done);
	const int32 Windows = static_cast<int32>(Back.shows.size()), Yards = static_cast<int32>(Back.draws.size());
	if (From.Num() != kBefore + Windows + Yards) return false;
	Back.stirred = From[yr::court::kScenes] != 0;
	for (int32 S = 0; S < Windows; ++S)
	{
		const int32 V = From[kBefore + S];
		if (V < 0 || V >= kShows) return false;
		const yr::court::Show Seen = ShowOf(V);
		if (Seen.scene >= 0 && Seen.how >= yr::court::kHows[Seen.scene]) return false;
		Back.shows[static_cast<size_t>(S)] = Seen;
	}
	for (int32 Y = 0; Y < Yards; ++Y) Back.draws[static_cast<size_t>(Y)] = static_cast<uint32_t>(From[kBefore + Windows + Y]);
	if (Back.stirred && Back.Right(Level) < 0) return false; // there must be a way out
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
	const yr::plan::P2 Yard = Court->yards[static_cast<size_t>(Court->right)].at;
	UE_LOG(LogYRCourt, Log, TEXT("The way out is in the yard at (%.0f, %.0f), %.0f m of walking away, behind it the place of Level %d; %d yards, %d windows with something behind them, %d rooms"),
		Yard.x * YRConv::M, Yard.z * YRConv::M, Court->walk, yr::court::kLead, static_cast<int32>(Court->yards.size()), static_cast<int32>(Court->stages.size()), Court->rooms);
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

void UYRCourtLevel::Changed(const std::vector<int>& Yards, yr::plan::P2 Here)
{
	for (int Yard : Yards)
	{
		Stale.Add(Yard);
		const yr::plan::P2 At = Court->yards[static_cast<size_t>(Yard)].at;
		if (yr::plan::Length(At - Here) < 30.0)
			if (USoundBase* Rings = Library->Find(TEXT("S_YRCourtRail"))) UGameplayStatics::PlaySoundAtLocation(this, Rings, YRConv::ToUE(At.x, At.z, 1.5), 0.5f, FMath::FRandRange(0.92f, 1.08f), 0.f, Range);
	}
	if (!Yards.empty()) PowerChanged(); // other windows are lit now
}

void UYRCourtLevel::Tick(APawn* Pawn, const yr::Camera2D& Cam, float DeltaSeconds)
{
	Super::Tick(Pawn, Cam, DeltaSeconds);
	if (Climbing >= 0) Climbed += DeltaSeconds;
	else if (!bOut)
	{
		Changed(yr::court::Watch(*Court, State, Cam, DeltaSeconds), yr::plan::P2{Cam.x, Cam.z});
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

FYRChunkJob UYRCourtLevel::ChunkWork(int32 Chunk) const { return [Made = Held, Chunk]() { return yr::mesh::BuildCourtChunk(In(Made), Chunk); }; }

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
	const bool bFirst = !State.stirred;
	To = yr::court::Climb(*Court, State, Climbing);
	if (bFirst) // the first time: all the curtains there are run on their rails while it is dark
	{
		std::vector<int> Every;
		for (int Yard = 0; Yard < static_cast<int>(Court->yards.size()); ++Yard) Every.push_back(Yard);
		Changed(Every, yr::plan::P2{To.x, To.z});
	}
	Climbing = -1;
	Fade(1.f, 0.f, static_cast<float>(kOpenSeconds), false);
	return true;
}

FString UYRCourtLevel::DebugText() const
{
	const int32 Right = State.Right(*Court);
	const yr::plan::P2 At = Right >= 0 ? Court->bays[static_cast<size_t>(Court->stages[static_cast<size_t>(Right)])].at : Court->yards[static_cast<size_t>(Court->right)].at;
	int32 OpenNow = 0;
	for (const yr::court::Show& S : State.shows) OpenNow += S.scene >= 0;
	return FString::Printf(TEXT("level13 seed %u | the way out (%.0f, %.0f) %s, Level %d behind it | %d windows open of %d | yards shown %d\n"), Court->seed,
		At.x * YRConv::M, At.z * YRConv::M, Right >= 0 ? TEXT("for now") : TEXT("once one has climbed"), yr::court::kLead, OpenNow, static_cast<int32>(State.shows.size()), Windows.Num()) + Super::DebugText();
}
