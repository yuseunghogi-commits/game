#include "YRMallLevel.h"

#include "Components/AudioComponent.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "YRConvert.h"
#include "YRLightRig.h"
#include "YRMaterialLibrary.h"
#include "YRSaveGame.h"
#include "YRSettings.h"
#include "Mesh/YRMallMesh.h"

DEFINE_LOG_CATEGORY_STATIC(LogYRMall, Log, All);

namespace
{
	/** S_YRMallTurn: the lamps strike again after this long (s). */
	constexpr double kDarkSeconds = 1.45, kShallowSeconds = 0.9, kPullSeconds = 0.5, kShakeSeconds = 0.35, kBoltAfter = 1.3, kBoltSeconds = 0.6, kLeafSeconds = 2.2;
	constexpr double kGateNearM = 9.0;
	/** By age: the light that is everywhere, as a share of the setting, and its colour; how fast the music goes and how loud it, the air and the ruin are. */
	struct FAge { float Even; FLinearColor Colour; float Pitch, Loud[3]; };
	const FAge kAges[yr::mall::kAges] = {
		{1.40f, FLinearColor(1.f, 0.95f, 0.86f), 1.00f, {0.50f, 0.45f, 0.f}},
		{1.20f, FLinearColor(1.f, 0.94f, 0.82f), 0.95f, {0.38f, 0.60f, 0.f}},
		{1.05f, FLinearColor(0.86f, 0.95f, 0.88f), 0.80f, {0.20f, 0.50f, 0.f}},
		{1.25f, FLinearColor(0.84f, 0.96f, 0.86f), 0.80f, {0.f, 0.f, 0.75f}},
	};
	yr::mall::V3 Core(const FVector& V, double Scale) { return {V.X / Scale, V.Z / Scale, V.Y / Scale}; }
	double Eased(double T) { return T * T * (3.0 - 2.0 * T); }
}

void UYRMallLevel::Take(const FYRMapPtr& InMap)
{
	Super::Take(InMap);
	Mall = &In(InMap);
	Map = &Mall->map;
	State = yr::mall::State();
	const FYRPlanLighting& L = UYRSettings::Get().MallLight;
	Style.Lumens = L.Lumens;
	Style.RadiusCm = L.RadiusCm;
	Style.BounceFraction = L.BounceFraction;
	Style.MinUnshadowedCm = L.MinUnshadowedRadiusCm;
	Style.AmbientLux = L.AmbientLux;
	Style.RealGain = L.RealGain;
	Style.RealFill = L.RealFill;
	Style.RealStops = L.RealStops;
	Style.SightM = 40.0;
	Style.HumVolume = 0.05f;
	Style.WhiteTemp = 5900.f;
	Style.DropM = yr::mall::kLampDrop;
	Style.SourceCm = FVector2D(116.0, 26.0);
	Style.Cold = FLinearColor(1.f, 0.96f, 0.86f);
	Style.Warm = FLinearColor(1.f, 0.88f, 0.68f);
	Style.Floor = FLinearColor(1.f, 0.95f, 0.86f);
	Style.Ambient = kAges[State.age].Colour;
}

bool UYRMallLevel::Restore(const UYRSaveGame& From)
{
	State = yr::mall::State();
	if (From.MapPrint != static_cast<int64>(yr::mall::Print(*Mall))) return false;
	if (From.Changed.Num() != 3 || From.Changed[0] < 0 || From.Changed[0] >= yr::mall::kAges) return true;
	State.age = From.Changed[0];
	for (int32 K = 0; K < 2; ++K) State.drawn[K] = From.Changed[K + 1] != 0;
	return true;
}

void UYRMallLevel::Save(UYRSaveGame& Into) const
{
	Into.MapPrint = static_cast<int64>(yr::mall::Print(*Mall));
	Into.Changed.Reset();
	Into.Changed.Add(State.age);
	for (bool bDrawn : State.drawn) Into.Changed.Add(bDrawn ? 1 : 0);
}

void UYRMallLevel::Open(AYRLightRig* InRig, UYRMaterialLibrary* InLibrary, UAudioComponent* InHum, USoundAttenuation* InRange)
{
	Super::Open(InRig, InLibrary, InHum, InRange);
	const auto Spawn = [this](const TCHAR* Name)
	{
		FActorSpawnParameters P;
		P.Name = MakeUniqueObjectName(GetWorld()->PersistentLevel, AYRPlanDoor::StaticClass(), Name);
		return GetWorld()->SpawnActor<AYRPlanDoor>(AYRPlanDoor::StaticClass(), FTransform::Identity, P);
	};
	GateOpen = 0;
	for (int32 K = 0; K < 2; ++K)
	{
		Pull[K] = Bolt[K] = State.drawn[K] ? 1.0 : 0.0;
		Leaves[K] = Spawn(TEXT("YRMallGate"));
		if (!Leaves[K]) continue;
		Leaves[K]->Build(yr::mesh::BuildMallGate(*Mall, K), Library);
		Leaves[K]->Swing(0.0);
	}
	if (Leaves[0]) { Leaves[0]->Fit(0, yr::mesh::BuildMallBolts(*Mall, Bolt[0], Bolt[1])); Leaves[0]->Fit(1, yr::mesh::BuildMallHandle(*Mall, 0, Pull[0], State.age)); }
	if (Leaves[1]) Leaves[1]->Fit(0, yr::mesh::BuildMallHandle(*Mall, 1, Pull[1], State.age));
	for (int32 K = 0; K < 3; ++K)
	{
		const yr::mall::Bar What = static_cast<yr::mall::Bar>(K);
		const yr::mesh::BarBuild Built = yr::mesh::BuildMallBar(*Mall, What);
		yr::mesh::DoorLeaf Leaf;
		Leaf.piece = Built.piece;
		Leaf.shut = Built.solid;
		Leaf.x = Leaf.z = Leaf.swing = 0;
		Bars[K] = Spawn(TEXT("YRMallBar"));
		bUp[K] = yr::mall::Barred(State, What);
		if (!Bars[K]) continue;
		Bars[K]->Build(Leaf, Library);
		Bars[K]->SetActorHiddenInGame(!bUp[K]);
		Bars[K]->SetActorEnableCollision(bUp[K]);
	}
	const TCHAR* const Loops[3] = {TEXT("S_YRMallMusic"), TEXT("S_YRMallLoop"), TEXT("S_YRMallRuin")};
	for (int32 K = 0; K < 3; ++K)
	{
		Heard[K] = kAges[State.age].Loud[K];
		UAudioComponent* Sounds = nullptr;
		if (USoundBase* Loop = Library->Find(Loops[K])) Sounds = UGameplayStatics::CreateSound2D(this, Loop, 1.f, 1.f, 0.f, nullptr, true, false);
		if (Sounds) { Sounds->SetVolumeMultiplier(FMath::Max(0.001f, Heard[K])); Sounds->Play(); }
		Voices.Add(Sounds);
	}
	Dip = 1.f;
	if (Rig) Rig->SetAmbient(Style.AmbientLux * kAges[State.age].Even, kAges[State.age].Colour);
	UE_LOG(LogYRMall, Log, TEXT("The Well: at (%.0f, %.0f); the handles at (%.0f, %.0f) and (%.0f, %.0f), %.0f and %.0f m of walking away"),
		Mall->middle.x * YRConv::M, Mall->middle.z * YRConv::M, Mall->handle[0].x * YRConv::M, Mall->handle[0].z * YRConv::M, Mall->handle[1].x * YRConv::M, Mall->handle[1].z * YRConv::M,
		Mall->handleWalk[0], Mall->handleWalk[1]);
}

void UYRMallLevel::Close()
{
	for (UAudioComponent* Plays : Voices) if (Plays) { Plays->Stop(); Plays->DestroyComponent(); }
	Voices.Reset();
	for (TObjectPtr<AYRPlanDoor>& Leaf : Leaves) { if (Leaf) Leaf->Destroy(); Leaf = nullptr; }
	for (TObjectPtr<AYRPlanDoor>& Bar : Bars) { if (Bar) Bar->Destroy(); Bar = nullptr; }
	Super::Close();
}

void UYRMallLevel::Play(const TCHAR* Name, double X, double Z, double Y, float Volume, float Pitch) const
{
	if (USoundBase* Sound = Library->Find(Name)) UGameplayStatics::PlaySoundAtLocation(this, Sound, YRConv::ToUE(X, Z, Y), Volume, Pitch, 0.f, Range);
}

void UYRMallLevel::Tick(APawn* Pawn, const yr::Camera2D& Cam, float DeltaSeconds)
{
	if (const int32 Way = Round.Step(*Mall, Cam.x, Cam.z)) Turn(Way, Cam);
	TickTurn(DeltaSeconds);
	Super::Tick(Pawn, Cam, DeltaSeconds);
	PoseBars(Cam);
	PoseHandles(DeltaSeconds);
	PoseGate(DeltaSeconds, Cam);
	Listen(Cam, DeltaSeconds);
}

void UYRMallLevel::Turn(int32 Way, const yr::Camera2D& Cam)
{
	const int32 Was = State.age;
	State.age = yr::mall::After(State.age, Way);
	bShallow = State.age == Was;
	Dark = bShallow ? kShallowSeconds : kDarkSeconds;
	if (USoundBase* Sound = Library->Find(TEXT("S_YRMallTurn"))) UGameplayStatics::PlaySound2D(this, Sound, bShallow ? 0.25f : 0.8f, Way > 0 ? 0.94f : 1.08f);
	if (bShallow) return;
	StateChanged();
	for (const int32 Chunk : ChunksUp()) Renew(Chunk);
	PowerChanged();
	for (int32 K = 0; K < 2; ++K) if (Leaves[K]) Leaves[K]->Fit(K == 0 ? 1 : 0, yr::mesh::BuildMallHandle(*Mall, K, Eased(Pull[K]), State.age));
	UE_LOG(LogYRMall, Log, TEXT("Once round: age %d is now %d (%d chunks to build again)"), Was, State.age, NumRenewing());
}

// once round: several a frame when frames are long, for all of it is to be up before the light comes back
int32 UYRMallLevel::ShowsNow(float DeltaSeconds) const { return NumRenewing() > 0 ? 1 + FMath::FloorToInt32(DeltaSeconds / 0.034f) : Super::ShowsNow(DeltaSeconds); }

void UYRMallLevel::TickTurn(float DeltaSeconds)
{
	if (Dark > 0.0) Dark -= DeltaSeconds;
	const float To = Dark > 0.0 || NumRenewing() > 0 ? (bShallow ? 0.45f : 0.f) : 1.f;
	Dip = To < Dip ? FMath::Max(To, Dip - DeltaSeconds / 0.10f) : FMath::Min(To, Dip + DeltaSeconds / 0.55f);
	const FAge& Is = kAges[State.age];
	if (Rig) Rig->SetAmbient(Style.AmbientLux * Is.Even * FMath::Max(0.10f, Dip), Is.Colour);
}

void UYRMallLevel::PoseBars(const yr::Camera2D& Cam)
{
	for (int32 K = 0; K < 3; ++K)
	{
		const bool bShut = yr::mall::Barred(State, static_cast<yr::mall::Bar>(K));
		if (bShut == bUp[K] || !Bars[K]) continue;
		const yr::mall::Opening& Way = K == 0 ? Mall->grille : Mall->shutOff[K - 1];
		const yr::plan::P2 Middle = (Way.a + Way.b) * 0.5;
		if (bShut && yr::plan::Length(Middle - yr::plan::P2{Cam.x, Cam.z}) < Way.w / 2 + 0.8) continue;
		bUp[K] = bShut;
		Bars[K]->SetActorHiddenInGame(!bShut);
		Bars[K]->SetActorEnableCollision(bShut);
	}
}

void UYRMallLevel::PoseHandles(float DeltaSeconds)
{
	bool bBolts = false;
	for (int32 K = 0; K < 2; ++K)
	{
		const double WasPull = Pull[K], WasShake = Shake[K];
		if (State.drawn[K]) Pull[K] = FMath::Min(1.0, Pull[K] + DeltaSeconds / kPullSeconds);
		Shake[K] = FMath::Max(0.0, Shake[K] - DeltaSeconds / kShakeSeconds);
		if ((Pull[K] != WasPull || Shake[K] != WasShake) && Leaves[K])
			Leaves[K]->Fit(K == 0 ? 1 : 0, yr::mesh::BuildMallHandle(*Mall, K, Eased(Pull[K]) + 0.05 * Shake[K] * FMath::Abs(FMath::Sin(Shake[K] * 14.0)), State.age));
		if (BoltIn[K] > 0.0)
		{
			BoltIn[K] -= DeltaSeconds;
			// it runs through the whole house, so it is heard everywhere, faintly
			if (BoltIn[K] <= 0.0) if (USoundBase* Sound = Library->Find(TEXT("S_YRMallBolt"))) UGameplayStatics::PlaySound2D(this, Sound, 0.22f, K ? 1.05f : 0.95f);
		}
		else if (State.drawn[K] && Bolt[K] < 1.0) { Bolt[K] = FMath::Min(1.0, Bolt[K] + DeltaSeconds / kBoltSeconds); bBolts = true; }
	}
	if (bBolts && Leaves[0]) Leaves[0]->Fit(0, yr::mesh::BuildMallBolts(*Mall, Eased(Bolt[0]), Eased(Bolt[1])));
}

void UYRMallLevel::PoseGate(float DeltaSeconds, const yr::Camera2D& Cam)
{
	// both bolts are up: it gives way when somebody comes to it
	if (!State.Open() || Bolt[0] < 1.0 || Bolt[1] < 1.0 || GateOpen >= 1.0) return;
	if (GateOpen <= 0.0)
	{
		if (bUp[0] || yr::plan::Length(yr::plan::P2{Mall->door.x - Cam.x, Mall->door.z - Cam.z}) > kGateNearM) return;
		Play(TEXT("S_YRMallGate"), Mall->door.x, Mall->door.z, 1.4, 1.f);
	}
	GateOpen = FMath::Min(1.0, GateOpen + DeltaSeconds / kLeafSeconds);
	for (AYRPlanDoor* Leaf : Leaves) if (Leaf) Leaf->Swing(Eased(GateOpen));
}

void UYRMallLevel::Listen(const yr::Camera2D& Cam, float DeltaSeconds)
{
	const int32 Shape = Map->FloorAt(yr::plan::P2{Cam.x, Cam.z});
	const int32 Kind = Shape < 0 ? static_cast<int32>(yr::mall::Walk) : Map->shapes[static_cast<size_t>(Shape)].kind;
	const bool bBehind = Kind == yr::mall::Back || Kind == yr::mall::Stock || Kind == yr::mall::Odd; // no loudspeakers there
	const FAge& Is = kAges[State.age];
	for (int32 K = 0; K < 3; ++K)
	{
		const float Dimmed = K == 2 ? 1.f : Dip, To = Is.Loud[K] * Dimmed * (bBehind ? (K == 0 ? 0.22f : 0.6f) : 1.f);
		Heard[K] += (To - Heard[K]) * FMath::Min(1.f, DeltaSeconds * (Dip < 1.f ? 9.f : 2.f));
		if (!Voices.IsValidIndex(K) || !Voices[K]) continue;
		Voices[K]->SetVolumeMultiplier(FMath::Max(0.001f, Heard[K]));
		if (K == 0 && Heard[0] < 0.02f && Voices[0]->PitchMultiplier != Is.Pitch) Voices[0]->SetPitchMultiplier(Is.Pitch); // while it cannot be heard
	}
	if (Voices.IsValidIndex(0) && Voices[0] && Dip >= 1.f && NumRenewing() == 0 && Voices[0]->PitchMultiplier != Is.Pitch) Voices[0]->SetPitchMultiplier(Is.Pitch);
}

FVector UYRMallLevel::StartLocation() const { return YRConv::ToUE(Mall->start.x, Mall->start.z, 0.0) + FVector(0, 0, 100); }
FRotator UYRMallLevel::StartRotation() const { return FRotator(0.f, static_cast<float>(YRConv::YawToUE(Mall->start.yaw)), 0.f); }

FYRChunkJob UYRMallLevel::ChunkWork(int32 Chunk) const { return [Made = Held, Chunk, Age = State.age]() { return yr::mesh::BuildMallChunk(In(Made), Chunk, Age); }; }

float UYRMallLevel::LampPower(int32 Lamp) const
{
	return yr::mall::StyleAt(*Mall, Lamp, State.age) == yr::mall::kOut ? 0.f : static_cast<float>(Map->lamps[static_cast<size_t>(Lamp)].power);
}

float UYRMallLevel::LampNow(int32 Lamp) const { return Dip * static_cast<float>(yr::mall::Burns(*Mall, Lamp, State.age, Time)); }

FVector2D UYRMallLevel::LampSize(int32 Lamp) const
{
	const int32 Sky = Mall->skyOf[static_cast<size_t>(Lamp)], Window = Mall->shutOf[static_cast<size_t>(Lamp)];
	if (Window >= 0) // the tube over what a shop shows
	{
		const yr::mall::Pane Pane = yr::mall::PaneOf(Mall->shuts[static_cast<size_t>(Window)]);
		return FVector2D((Pane.x1 - Pane.x0 - 0.1) * YRConv::M, 4.0);
	}
	const int32 Thing = Mall->thingOf[static_cast<size_t>(Lamp)];
	if (Thing >= 0) return Map->lamps[static_cast<size_t>(Lamp)].side ? FVector2D(55.0, 90.0) : FVector2D(16.0, 16.0); // the pane of a machine; the lamp of a booth
	if (Sky < 0) return Style.SourceCm;
	const yr::mall::Sky& S = Mall->skies[static_cast<size_t>(Sky)];
	return FVector2D(FMath::Min(600.0, S.l * YRConv::M), FMath::Min(600.0, S.w * YRConv::M));
}

bool UYRMallLevel::GivesWay(int32 Lamp) const { return Mall->shutOf[static_cast<size_t>(Lamp)] >= 0 || Mall->thingOf[static_cast<size_t>(Lamp)] >= 0; }

FLinearColor UYRMallLevel::LampColour(int32 Lamp) const
{
	if (Mall->skyOf[static_cast<size_t>(Lamp)] >= 0) return FLinearColor(0.88f, 0.96f, 0.92f); // an overcast morning
	if (State.age == 2) return FLinearColor(0.90f, 1.f, 0.90f);
	return Super::LampColour(Lamp);
}

FString UYRMallLevel::AimHint(const FVector& Eye, const FVector& Look) const
{
	const int32 Which = yr::mall::AimedAt(*Mall, Core(Eye, YRConv::M), Core(Look, 1.0));
	return Which < 0 || State.drawn[Which] ? FString() : FString(TEXT("Left click / E: turn the handle"));
}

void UYRMallLevel::Use(const FVector& Eye, const FVector& Look)
{
	const int32 Which = yr::mall::AimedAt(*Mall, Core(Eye, YRConv::M), Core(Look, 1.0));
	if (Which < 0 || State.drawn[Which] || Shake[Which] > 0.0) return;
	const yr::mall::V3 At = yr::mall::PlaceOf(*Mall, Which);
	if (!yr::mall::Turns(State.age))
	{
		Shake[Which] = 1.0; // rusted fast
		Play(TEXT("S_YRMallStuck"), At.x, At.z, At.y, 0.9f);
		return;
	}
	State.drawn[Which] = true;
	BoltIn[Which] = kBoltAfter;
	Play(TEXT("S_YRMallHandle"), At.x, At.z, At.y, 0.9f);
}

bool UYRMallLevel::IsPastWayOut(const FVector& Where) const
{
	double X, Z;
	YRConv::FromUE(Where, X, Z);
	return GateOpen > 0.6 && yr::mall::PastDoor(*Mall, X, Z);
}

FString UYRMallLevel::DebugText() const
{
	return FString::Printf(TEXT("level5 seed %u | age %d, %.0f%% round | the Well (%.0f, %.0f) | handles (%.0f, %.0f) %s, (%.0f, %.0f) %s\n"), Mall->seed, State.age, 100.0 * Round.gone / (2.0 * UE_DOUBLE_PI),
		Mall->middle.x * YRConv::M, Mall->middle.z * YRConv::M, Mall->handle[0].x * YRConv::M, Mall->handle[0].z * YRConv::M, State.drawn[0] ? TEXT("drawn") : TEXT("in place"),
		Mall->handle[1].x * YRConv::M, Mall->handle[1].z * YRConv::M, State.drawn[1] ? TEXT("drawn") : TEXT("in place")) + Super::DebugText();
}
