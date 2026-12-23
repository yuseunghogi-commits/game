// Level 0.5 (Core/YRDrift.h) in the game: blocks adrift in the mist, where any of six directions can be down.
//
//   drift::Walker, the player's wishes ---> where the eye is and how it is turned; the pawn is only carried along
//   mesh::BuildDriftCell, light and all --> AYRDriftBlocks (all of it kept, handed over nearest first)
//
// The engine lights nothing here, stops nothing and drops nothing: the core does, and its tests cover it.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "YRPlanLevel.h"
#include "Core/YRDrift.h"
#include "Core/YRDriftWalk.h"
#include "Mesh/YRDriftMesh.h"
#include "YRDriftLevel.generated.h"

/** The level laid out, with its light and its meshes: all that takes time happens before one gets there. */
struct FYRDriftMap final : FYRMap
{
	yr::drift::Map Level;
	yr::mesh::DriftCells Cells;
	std::vector<yr::mesh::Piece> Built; // by cell
};

/** Everything of the level that is seen. */
UCLASS(NotPlaceable)
class YELLOWROOMS_API AYRDriftBlocks : public AActor
{
	GENERATED_BODY()
public:
	AYRDriftBlocks();
	void Begin(int32 Cells, int32 Pictures, const UYRMaterialLibrary* InLibrary);
	bool Has(int32 Cell) const { return Cells.IsValidIndex(Cell) && Cells[Cell]; }
	void ShowCell(int32 Cell, const yr::mesh::Piece& Piece);
	void ShowPicture(int32 Picture, const yr::mesh::Piece& Piece);
	void ShowSheets(const yr::mesh::Buffer& Sheets);
	/** The mist goes with the eye. */
	void MoveSky(const FVector& Eye);
	int32 NumShown() const;

private:
	UProceduralMeshComponent* NewMesh(const TCHAR* Name);

	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> Cells;
	UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> Pictures;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Sheets;
	UPROPERTY() TObjectPtr<UProceduralMeshComponent> Sky;
	UPROPERTY() TObjectPtr<const UYRMaterialLibrary> Library;
};

UCLASS()
class YELLOWROOMS_API UYRDriftLevel : public UYRPlanLevel
{
	GENERATED_BODY()
public:
	static FYRMapPtr LayOut(uint32 Seed);
	static FYRDriftMap& In(const FYRMapPtr& Made) { return static_cast<FYRDriftMap&>(*Made); }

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
	virtual bool IsPastWayOut(const FVector& Where) const override;
	virtual void Save(UYRSaveGame& Into) const override;
	virtual FString DebugText() const override;

	/** What a save keeps, and back again; false when it does not fit this map. */
	static void Pack(const yr::drift::Map& Level, const yr::drift::Walker& Walker, UYRSaveGame& Into);
	static bool Unpack(const UYRSaveGame& From, yr::drift::Map& Level, yr::drift::Walker& Walker);

private:
	/** Hand over cells, the nearest first: up to `Budget`, and whatever is within `MustM`. */
	void Upload(int32 Budget, double MustM);
	void Listen(float DeltaSeconds);

	FYRDriftMap* Drift = nullptr; // what the base holds
	yr::drift::Walker Walker;
	yr::drift::Gaze Gaze;
	std::vector<double> ShownSet; // by picture: how far together it is on screen
	double Clear = 0;             // how far off the mist begins (m)
	double ShutTimer = 0, Shut = 0;
	float Humming = 0.f;
	bool bTold = false;
	UPROPERTY() TObjectPtr<AYRDriftBlocks> Blocks;
};
