// The corridor that leads out of Level 0 (Core/YRSeam.h): outside the outer wall, so it is an actor of its own that is
// never rebuilt while the world stands. It brings its own three lamps, which burn only while the player is near.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "YRSeamCorridor.generated.h"

class UProceduralMeshComponent;
class URectLightComponent;
class USpotLightComponent;
class UYRCollisionSet;
class UYRMaterialLibrary;
namespace yr { class World; }

UCLASS(NotPlaceable)
class YELLOWROOMS_API AYRSeamCorridor : public AActor
{
	GENERATED_BODY()
public:
	AYRSeamCorridor();
	void Build(const yr::World& World, const UYRMaterialLibrary* Library);
	/** Its lamps on or off. Cheap when nothing changes. */
	void Wake(bool bNear);
	int32 NumCollisionBoxes() const;

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Surfaces;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Mist;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UYRCollisionSet> Collision;
	UPROPERTY(VisibleAnywhere) TArray<TObjectPtr<URectLightComponent>> Lamps; // the last is what the mist sends in
	UPROPERTY(VisibleAnywhere) TArray<TObjectPtr<USpotLightComponent>> Bounce;
	bool bAwake = false;
};
