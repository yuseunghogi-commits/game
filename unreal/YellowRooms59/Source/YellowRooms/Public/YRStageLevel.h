// Levels 8 to 12 in the game. Each is a yr::stage::Stage (Mesh/YRStage.h), which knows its own map, its rule, how one moves
// in it and how it is lit; the core's tests play it through. This only shows and sounds what the stage says there is:
//
//   Stage::Wanted, Part ----> AYRStageParts (meshes made on worker threads, the nearest first, handed over a few a frame)
//   Stage::MoverAt ---------> the same, what moves
//   Stage::Step, ViewNow ---> where the eye is; the pawn is only carried along
//   Stage::cues, Hear ------> sounds
//
// The engine lights nothing here and stops nothing: light comes with the meshes (M_YROwn), solidity from the core.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "YRPlanLevel.h"
#include "Mesh/YRStage.h"
#include <map>
#include <memory>
#include <mutex>
#include <utility>
#include "YRStageLevel.generated.h"

class UMaterialInstanceDynamic;

/** A mesh by its part and how it looks. */
using FYRPartKey = std::pair<int, int>;
using FYRPiecePtr = std::shared_ptr<const yr::mesh::Piece>;

/** The level laid out, and the meshes round its start: made before one gets there. */
struct FYRStageMap final : FYRMap
{
	std::shared_ptr<yr::stage::Stage> Stage;
	std::map<FYRPartKey, FYRPiecePtr> Ready;
};

/** Meshes being made on worker threads. Kept alive by the work itself, so it may outlast the level that asked. */
struct FYRPartWork
{
	std::mutex Lock;
	std::map<FYRPartKey, FYRPiecePtr> Done;
	int32 Running = 0;
};

/** Everything of the level that is seen: one component for every part that is wanted, and one for everything that moves. */
UCLASS(NotPlaceable)
class YELLOWROOMS_API AYRStageParts : public AActor
{
	GENERATED_BODY()
public:
	AYRStageParts();
	void Begin(UYRMaterialLibrary* InLibrary) { Library = InLibrary; }
	/** Show a part `At` its place; `Copy` tells the places of the same part apart. */
	void Show(int32 Part, int32 Copy, int32 Look, const FVector& At, const yr::mesh::Piece& Piece);
	/** Is it up, and as what? -1: no. */
	int32 LookOf(int32 Part, int32 Copy) const;
	/** `bAsleep`: ready, but not to be seen now. */
	void Place(int32 Part, int32 Copy, const FVector& At, bool bAsleep, double Now);
	/** Take down what nobody has wanted for a while. */
	void Clear(double Now, double KeepSeconds);
	/** What moves: number `Mover` is `Piece` now, there and turned so; null hides it. */
	void Move(int32 Mover, int32 PieceNumber, const yr::mesh::Piece* Piece, const FTransform& Where, const FLinearColor& Light);
	bool Holds(int32 Mover, int32 PieceNumber) const { return Movers.IsValidIndex(Mover) && Movers[Mover].Piece == PieceNumber; }
	int32 NumShown() const { return Shown.Num(); }

private:
	struct FShown { int32 Slot = -1, Look = 0; double Wanted = 0; };
	struct FMover { int32 Slot = -1, Piece = -1; FLinearColor Light = FLinearColor(-1.f, 0.f, 0.f); };
	int32 Take();

	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> Meshes;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> Paints; // of what moves: lit as it goes
	UPROPERTY() TObjectPtr<UYRMaterialLibrary> Library;
	TArray<int32> Free;
	TMap<TPair<int32, int32>, FShown> Shown;
	TArray<FMover> Movers;
	TMap<int32, TArray<int32>> PaintsOf; // by mover
};

UCLASS()
class YELLOWROOMS_API UYRStageLevel : public UYRPlanLevel
{
	GENERATED_BODY()
public:
	/** Lay one out; as FYRPlanKind::LayOut of the level that Make makes. */
	template <std::unique_ptr<yr::stage::Stage> (*Make)()> static FYRMapPtr LayOut(uint32 Seed) { return LayOutAny(Seed, Make); }
	static FYRMapPtr LayOutAny(uint32 Seed, std::unique_ptr<yr::stage::Stage> (*Make)());
	static FYRStageMap& In(const FYRMapPtr& Made) { return static_cast<FYRStageMap&>(*Made); }

	virtual void Take(const FYRMapPtr& InMap) override;
	virtual bool Restore(const UYRSaveGame& From) override;
	virtual void Open(AYRLightRig* InRig, UYRMaterialLibrary* InLibrary, UAudioComponent* InHum, USoundAttenuation* InRange) override;
	virtual void Close() override;
	virtual void Prepare(const FVector& Where, double WithinM) override;
	virtual void Tick(APawn* Pawn, const yr::Camera2D& Cam, float DeltaSeconds) override;
	virtual bool MovesPlayer() const override { return true; }
	virtual void PosePlayer(APawn* Pawn) const override;
	virtual FVector StartLocation() const override;
	virtual FRotator StartRotation() const override;
	virtual FString AimHint(const FVector& Eye, const FVector& Look) const override;
	virtual void Use(const FVector& Eye, const FVector& Look) override;
	virtual int32 Deed() const override { return Stage ? Stage->Deed() : 0; }
	virtual bool IsWayOutOpen() const override;
	virtual bool IsPastWayOut(const FVector& Where) const override;
	virtual void Save(UYRSaveGame& Into) const override;
	virtual FString DebugText() const override;

	/** What a save keeps, and back again; false when it does not fit this map. */
	static void Pack(const yr::stage::Stage& Stage, UYRSaveGame& Into);
	static bool Unpack(const UYRSaveGame& From, yr::stage::Stage& Stage);

private:
	/** Show what is wanted, up to `Budget` new parts, and whatever is within `MustM` even if it has to be waited for. */
	void Follow(int32 Budget, double MustM);
	void ShowMovers();
	void Listen(float DeltaSeconds);
	/** The mesh if it is there by now; asks for it otherwise. */
	FYRPiecePtr Fetch(const FYRPartKey& Key, bool bWait);

	std::shared_ptr<yr::stage::Stage> Stage; // what the base holds
	std::shared_ptr<FYRPartWork> Work;
	std::map<FYRPartKey, FYRPiecePtr> Ready;
	std::map<FYRPartKey, bool> Asked;
	std::map<int, FYRPiecePtr> Small; // what moves
	std::vector<int> Soon;            // and what of that may be wanted soon
	std::vector<yr::stage::Want> Wants;
	std::vector<yr::stage::Loop> Loops;
	int32 Missing = 0;
	UPROPERTY() TObjectPtr<AYRStageParts> Parts;
	UPROPERTY() TMap<FString, TObjectPtr<UAudioComponent>> Playing;
};
