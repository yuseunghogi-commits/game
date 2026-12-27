#include "YRCreatures.h"

#include "YRAcoustics.h"
#include "Async/Async.h"
#include "Core/YRMotion.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "ProceduralMeshComponent.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "YRConvert.h"
#include "YRMaterialLibrary.h"
#include "YRPlanLevel.h"
#include "YRUpload.h"

DEFINE_LOG_CATEGORY_STATIC(LogYRCreatures, Log, All);

/** One pose of a body: made by a worker, uploaded by the game thread together with the place it belongs to, so that feet stay where they stand. */
struct FYRBodyFrame
{
	std::vector<YRUpload::FSection> Hides; // as Body::hides
	FVector At = FVector::ZeroVector;
	double Yaw = 0;
	double Size = 1;
	bool bLies = false; // the skin somebody has left: it does not move any more
};

namespace
{
	/** Closer than this a body is shown as fine as it is meant (m); a little further before it goes back. */
	constexpr double kFineM = 9.0, kCoarseM = 11.0;
	/** A pose no more often than this (s): in view close by, further off, and out of sight (where its shadow still shows). */
	constexpr double kEvery = 0.0, kEveryFar = 1.0 / 30.0, kEveryUnseen = 0.1;
	constexpr double kFarM = 18.0;

	bool IsBare(int32 Suit) { return Suit >= 2; }
	bool IsFine(int32 Suit) { return Suit % 2 == 0; }

	const TCHAR* NameOf(yr::beast::Sound S)
	{
		using yr::beast::Sound;
		switch (S)
		{
		case Sound::Growl: return TEXT("S_YRBeastGrowl");
		case Sound::Bark: return TEXT("S_YRBeastBark");
		case Sound::Pant: return TEXT("S_YRBeastPant");
		case Sound::Claws: return TEXT("S_YRBeastClaws");
		case Sound::Mumble: return TEXT("S_YRBeastMumble");
		case Sound::Rip: return TEXT("S_YRBeastRip");
		case Sound::Shriek: return TEXT("S_YRBeastShriek");
		case Sound::Steps: return TEXT("S_YRBeastSteps");
		case Sound::Grin: return TEXT("S_YRBeastGrin");
		case Sound::Moan: return TEXT("S_YRBeastMoan");
		case Sound::Scratch: return TEXT("S_YRBeastScratch");
		case Sound::Horn: return TEXT("S_YRBeastHorn");
		case Sound::Splash: return TEXT("S_YRBeastSplash");
		case Sound::Skitter: return TEXT("S_YRBeastSkitter");
		case Sound::Flutter: return TEXT("S_YRBeastFlutter");
		default: return TEXT("S_YRBeastThump");
		}
	}

	/** A body seen from the way it looks along -z in the core's frame, which is -90 degrees in Unreal's. */
	double ActorYaw(double Yaw) { return YRConv::YawToUE(Yaw) + 90.0; }
}

// ------------------------------------------------------------------------------------------- one

AYRCreature::AYRCreature()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	RootComponent = Root;
	for (const TCHAR* Name : {TEXT("Fine"), TEXT("Coarse"), TEXT("InsideFine"), TEXT("InsideCoarse")})
	{
		UProceduralMeshComponent* M = YRUpload::MakeMesh(this, Name, Root);
		M->SetVisibility(false);
		Meshes.Add(M);
	}
}

void AYRCreature::Begin(const yr::beast::Beast& Now, const UYRMaterialLibrary* InLibrary)
{
	Library = InLibrary;
	Kind = Now.kind;
	Look = Now.look;
	// eyes and teeth in the dark: what is lit up throws no shadow
	for (UProceduralMeshComponent* M : Meshes) M->SetCastShadow(Kind != yr::beast::Kind::Smiler);
	Ask(1);
	Ask(0);
}

void AYRCreature::Ask(int32 Suit)
{
	FSuit& S = Suits[Suit];
	if (S.Body || S.Coming.IsValid()) return;
	S.Coming = Async(EAsyncExecution::ThreadPool, [Which = Kind, Who = Look, bBare = IsBare(Suit), Detail = IsFine(Suit) ? 1.0 : 2.0]()
	{
		return std::shared_ptr<const yr::mesh::Body>(std::make_shared<yr::mesh::Body>(yr::mesh::BuildBody(Which, Who, bBare, Detail)));
	});
}

void AYRCreature::Show(int32 Suit, const FYRBodyFrame& Frame)
{
	FSuit& S = Suits[Suit];
	UProceduralMeshComponent* M = Meshes[Suit];
	const std::vector<yr::mesh::Hide>& Hides = S.Body->hides;
	for (int32 K = 0; K < static_cast<int32>(Hides.size()); ++K)
	{
		const YRUpload::FSection& Sec = Frame.Hides[static_cast<size_t>(K)];
		if (!S.bUp) YRUpload::ShowSection(M, K, Sec, Library ? Library->Body(Hides[static_cast<size_t>(K)].surface) : nullptr);
		else M->UpdateMeshSection_LinearColor(K, Sec.V, Sec.N, Sec.UV0, Sec.UV1, TArray<FVector2D>(), TArray<FVector2D>(), Sec.C, Sec.T, false);
	}
	S.bUp = true;
	M->SetWorldLocationAndRotation(Frame.At, FRotator(0.0, Frame.Yaw, 0.0));
	M->SetWorldScale3D(FVector(Frame.Size));
	S.bLies = Frame.bLies;
}

bool AYRCreature::Move(int32 Suit, const yr::beast::Beast& Now, double Time, double EveryS)
{
	FSuit& S = Suits[Suit];
	if (S.Coming.IsValid() && S.Coming.IsReady())
	{
		S.Body = S.Coming.Get();
		S.Coming = TFuture<std::shared_ptr<const yr::mesh::Body>>();
	}
	if (!S.Body) { Ask(Suit); return false; }
	if (S.Moving.IsValid())
	{
		if (!S.Moving.IsReady()) return S.bUp;
		Show(Suit, *S.Moving.Get());
		S.Moving = TFuture<std::shared_ptr<const FYRBodyFrame>>();
	}
	if (S.bLies) return true;
	if (S.LastS >= 0 && Time - S.LastS < EveryS) return S.bUp;
	S.LastS = Time;
	S.Moving = Async(EAsyncExecution::ThreadPool, [Body = S.Body, Beast = Now, Time, bBare = IsBare(Suit), bFlip = UYRSettings::Get().bFlipWinding]()
	{
		const std::shared_ptr<FYRBodyFrame> Out = std::make_shared<FYRBodyFrame>();
		const yr::mesh::Limbs Pose = yr::mesh::PoseOf(*Body, Beast, Time);
		const bool bLeft = Beast.kind == yr::beast::Kind::Stealer && !bBare; // what it comes out of
		Out->Hides.resize(Body->hides.size());
		for (size_t K = 0; K < Body->hides.size(); ++K)
		{
			yr::mesh::Buffer Moved;
			yr::mesh::Move(Body->hides[K], Pose, Body->bones, Moved);
			if (Beast.kind == yr::beast::Kind::Smiler)
				for (size_t C = 0; C < Moved.col.size(); ++C) if (C % 4 < 3) Moved.col[C] *= static_cast<float>(Beast.shown);
			if (bLeft) yr::mesh::Drop(Moved, Beast.bare);
			YRUpload::ToSection(Moved, Out->Hides[K], false, bFlip);
		}
		const yr::mesh::Spot Where = yr::mesh::SpotOf(Beast, bBare);
		Out->At = YRConv::ToUE(Where.at.x, Where.at.z);
		Out->At.Z += Where.height * YRConv::M; // of the floor it is on; a moth: of itself
		Out->Yaw = ActorYaw(Where.yaw);
		if (bBare) Out->Size = yr::mesh::SizeOut(Beast.bare, true);
		Out->bLies = bLeft && Beast.bare >= yr::mesh::kLies;
		return std::shared_ptr<const FYRBodyFrame>(Out);
	});
	return S.bUp;
}

void AYRCreature::Follow(const yr::beast::Beast& Now, double Time, double AwayM, bool bInView)
{
	const double Every = !bInView ? kEveryUnseen : AwayM > kFarM ? kEveryFar : kEvery;
	const bool bWasFine = Meshes[0]->IsVisible() || Meshes[2]->IsVisible();
	const bool bFine = AwayM < (bWasFine ? kCoarseM : kFineM);
	const bool bStealer = Kind == yr::beast::Kind::Stealer;
	// what is inside is built as soon as it may be wanted: long before it is seen
	if (bStealer && Now.mood != yr::beast::Mood::Roam) { Ask(3); Ask(2); }
	const bool bInner = bStealer && yr::mesh::SizeOut(Now.bare, true) > 0;
	for (int32 Pair = 0; Pair < 2; ++Pair)
	{
		const bool bOn = Pair == 0 || bInner; // the skin it has left stays where it fell
		const int32 Best = Pair * 2 + (bFine ? 0 : 1), Other = Pair * 2 + (bFine ? 1 : 0);
		bool bBest = false, bOther = false;
		if (bOn)
		{
			bBest = Move(Best, Now, Time, Every);
			if (!bBest) bOther = Move(Other, Now, Time, Every); // until it is there
		}
		Meshes[Best]->SetVisibility(bBest);
		Meshes[Other]->SetVisibility(bOther);
	}
}

// ------------------------------------------------------------------------------------------- all

bool UYRCreatures::LivesIn(int32 Level) { return yr::beast::HerdOf(Level).Any(); }

void UYRCreatures::Open(int32 Level, const yr::World* World, const UYRPlanLevel* Place, UYRMaterialLibrary* InLibrary, uint32 Seed)
{
	Close();
	Library = InLibrary;
	if (Library) Library->LoadBodies();
	if (Place)
	{
		std::unique_ptr<yr::beast::PlanField> Plan = std::make_unique<yr::beast::PlanField>(*Place->GetMap(), [Place](const yr::plan::Prop& P) { return Place->WalksOver(P); }, [Place](int K) { return static_cast<double>(Place->GivesNow(K)); });
		Plan->floor = [Place](yr::plan::P2 Q) { return Place->FloorAt(Q); };
		Plan->wet = [Place](yr::plan::P2 Q) { return Place->IsWet(Q); };
		Field = std::move(Plan);
	}
	else if (World) Field = std::make_unique<yr::beast::WorldField>(*World);
	else return;
	Pack = std::make_unique<yr::beast::Pack>(*Field, yr::beast::HerdOf(Level), Seed);
	Async(EAsyncExecution::ThreadPool, []() { yr::motion::Ready(); }); // how people move is unpacked before anybody comes
	Range = NewObject<USoundAttenuation>(this);
	YRAcoustics::Shape(*Range, 150.f, 2400.f);
}

void UYRCreatures::Close()
{
	for (auto& KV : Actors) if (KV.Value) KV.Value->Destroy();
	Actors.Reset();
	Pack.reset(); // it looks at the field
	Field.reset();
	Trail.Clear();
}

void UYRCreatures::Calm()
{
	if (Pack) Pack->Calm();
	for (auto& KV : Actors) if (KV.Value) KV.Value->Destroy();
	Actors.Reset();
}

FVector UYRCreatures::Push() const
{
	const yr::beast::P2 P = Pack ? Pack->Push() : yr::beast::P2{};
	return FVector(P.x, P.z, 0.0);
}

bool UYRCreatures::Wake(const yr::Camera2D& Cam, yr::plan::Pose& At) const
{
	return Field && Trail.Wake(*Field, yr::beast::P2{Cam.x, Cam.z}, 35.0, At);
}

void UYRCreatures::Tick(const yr::Camera2D& Cam, double SpeedMs, bool bStooped, float DeltaSeconds)
{
	if (!Pack) return;
	yr::beast::Watcher Who;
	Who.at = yr::beast::P2{Cam.x, Cam.z};
	Who.yaw = Cam.yaw;
	Who.speed = SpeedMs;
	Who.stooped = bStooped;
	Trail.Walk(Who.at, Cam.yaw);
	Pack->Step(Who, FMath::Min(static_cast<double>(DeltaSeconds), 0.1)); // after a hitch nobody has crossed a room
	Sounds();

	TSet<int32> Here;
	for (const yr::beast::Beast& B : Pack->All())
	{
		Here.Add(B.id);
		TObjectPtr<AYRCreature>& A = Actors.FindOrAdd(B.id);
		if (!A)
		{
			FActorSpawnParameters P;
			P.Name = MakeUniqueObjectName(GetWorld()->PersistentLevel, AYRCreature::StaticClass(), TEXT("YRCreature"));
			A = GetWorld()->SpawnActor<AYRCreature>(AYRCreature::StaticClass(), FTransform::Identity, P);
			if (!A) continue;
			A->Begin(B, Library);
		}
		A->Follow(B, Pack->Time(), yr::plan::Length(B.at - Who.at), yr::beast::LooksAt(Who, B.at, Cam.hfov / 2 + 0.25));
	}
	for (auto It = Actors.CreateIterator(); It; ++It)
		if (!Here.Contains(It.Key())) { if (It.Value()) It.Value()->Destroy(); It.RemoveCurrent(); }
}

void UYRCreatures::Sounds()
{
	if (!Library) return;
	for (const yr::beast::Heard& H : Pack->Sounds())
		if (USoundBase* S = Library->Find(NameOf(H.what)))
			UGameplayStatics::PlaySoundAtLocation(this, S, YRConv::ToUE(H.at.x, H.at.z, H.height), static_cast<float>(H.volume), FMath::FRandRange(0.94f, 1.06f), 0.f, Range);
}

FString UYRCreatures::DebugText() const
{
	if (!Pack) return FString();
	static const TCHAR* const Kinds[] = {TEXT("smiler"), TEXT("hound"), TEXT("skin-stealer"), TEXT("faceling"), TEXT("wretch"), TEXT("duller"), TEXT("partygoer"), TEXT("drowner"), TEXT("clump"), TEXT("moth")};
	static_assert(sizeof(Kinds) / sizeof(Kinds[0]) == yr::beast::kKinds, "a name for each");
	static const TCHAR* const Moods[] = {TEXT("roams"), TEXT("watches"), TEXT("comes"), TEXT("cowers"), TEXT("sheds"), TEXT("chases"), TEXT("searches"), TEXT("leaves")};
	FString Out = FString::Printf(TEXT("creatures %d"), static_cast<int32>(Pack->All().size()));
	for (const yr::beast::Beast& B : Pack->All())
		Out += FString::Printf(TEXT(" | %s %s (%.0f, %.0f)"), Kinds[static_cast<int32>(B.kind)], Moods[static_cast<int32>(B.mood)], B.at.x * YRConv::M, B.at.z * YRConv::M);
	return Out;
}
