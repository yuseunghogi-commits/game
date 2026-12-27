// The creatures of the level the player is in (Core/YRBeast.h has how they behave, Mesh/YRBeastMesh.h their bodies).
//
//   yr::beast::Pack --> where each one is and what it does --> AYRCreature (body, moved by worker threads)
//                   --> what is heard, a push, being caught --> UYRWorldSubsystem
//
// Smilers, Hounds, Skin-Stealers, Facelings, Wretches, Dullers, Partygoers, Drowners, Clumps and Deathmoths are based on
// the Backrooms Wiki (CC BY-SA 3.0), and how those on two feet move on the recordings of 100STYLE (CC BY 4.0): see CREDITS.md.
#pragma once

#include <memory>

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "GameFramework/Actor.h"
#include "UObject/Object.h"
#include "Core/YRBeast.h"
#include "Core/YRSense.h"
#include "Mesh/YRBeastMesh.h"
#include "YRCreatures.generated.h"

class UProceduralMeshComponent;
class USoundAttenuation;
class UYRMaterialLibrary;
class UYRPlanLevel;
struct FYRBodyFrame; // a body in one pose, as the engine's arrays

/** One creature. Its body is built by a worker (up to two seconds, while nobody sees it yet) and moved by others. */
UCLASS(NotPlaceable)
class YELLOWROOMS_API AYRCreature : public AActor
{
	GENERATED_BODY()
public:
	AYRCreature();
	void Begin(const yr::beast::Beast& Now, const UYRMaterialLibrary* InLibrary);
	/** Show it as it is now. AwayM: from the eye; bInView: roughly before it. */
	void Follow(const yr::beast::Beast& Now, double Time, double AwayM, bool bInView);

	/** The person it is (or seems to be) and what is inside a skin-stealer, each as it is meant and half as fine for further off. */
	static constexpr int32 kSuits = 4;

private:
	struct FSuit
	{
		TFuture<std::shared_ptr<const yr::mesh::Body>> Coming;
		std::shared_ptr<const yr::mesh::Body> Body;
		TFuture<std::shared_ptr<const FYRBodyFrame>> Moving; // the pose being worked out
		double LastS = -1;                                   // when that was asked for
		bool bUp = false;                                    // its sections exist
		bool bLies = false;                                  // it is done moving for good
	};
	void Ask(int32 Suit);
	/** Take in what is ready and have the next pose worked out; true when it can be shown. */
	bool Move(int32 Suit, const yr::beast::Beast& Now, double Time, double EveryS);
	void Show(int32 Suit, const FYRBodyFrame& Frame);

	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TArray<TObjectPtr<UProceduralMeshComponent>> Meshes; // by suit
	UPROPERTY() TObjectPtr<const UYRMaterialLibrary> Library;
	FSuit Suits[kSuits];
	yr::beast::Kind Kind = yr::beast::Kind::Smiler;
	uint32 Look = 0;
};

UCLASS()
class YELLOWROOMS_API UYRCreatures : public UObject
{
	GENERATED_BODY()
public:
	/** Has the level of this number any? */
	static bool LivesIn(int32 Level);
	/** One of the two is the level: Place from Level 2 on, else World. Both must outlive this, or Close first. */
	void Open(int32 Level, const yr::World* World, const UYRPlanLevel* Place, UYRMaterialLibrary* InLibrary, uint32 Seed);
	void Close();
	/** Each frame. Speed in m/s. */
	void Tick(const yr::Camera2D& Cam, double SpeedMs, bool bStooped, float DeltaSeconds);
	/** One has got hold of the player in the latest frame. */
	bool Caught() const { return Pack && Pack->Caught(); }
	/** Which way the player is struck in the latest frame; zero for not. */
	FVector Push() const;
	/** Somewhere the player has been, out of sight of where they are; false when they have not come far. */
	bool Wake(const yr::Camera2D& Cam, yr::plan::Pose& At) const;
	/** Everything goes, and stays away for a while. */
	void Calm();
	FString DebugText() const;

private:
	void Sounds();

	std::unique_ptr<yr::beast::Field> Field;
	std::unique_ptr<yr::beast::Pack> Pack;
	yr::beast::Trail Trail;
	UPROPERTY() TMap<int32, TObjectPtr<AYRCreature>> Actors; // by the creature's number
	UPROPERTY() TObjectPtr<UYRMaterialLibrary> Library;
	UPROPERTY() TObjectPtr<USoundAttenuation> Range;
};
