// One material per surface kind (yr::mesh::Surface) that the level uses, and its sounds, loaded from the assets that
// Content/Python/yr_setup.py creates. If an asset is missing (the setup script has not been run),
// a tinted engine material stands in and a warning is logged once: the game stays playable.
#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Mesh/YRRegionMesh.h"
#include "YRMaterialLibrary.generated.h"

class UMaterialInterface;
class USoundBase;

UCLASS()
class YELLOWROOMS_API UYRMaterialLibrary : public UObject
{
	GENERATED_BODY()
public:
	/** Load what this kind of level uses (game thread; once per level). */
	void Load(yr::Layout Layout);
	/** Null for a surface this level does not use, and for stains whose material is missing: those are left out. */
	UMaterialInterface* Get(yr::mesh::Surface S) const;
	USoundBase* HumLoop() const { return Hum; }
	/** The large hall's own sound; null in Level 0. */
	USoundBase* RoomLoop() const { return Room; }
	/** A drop of water; null in Level 0. */
	USoundBase* Drip() const { return DripSound; }
	USoundBase* Flicker() const { return FlickerSound; }
	/** Level 1's way out: a key of its pad, a wrong number, the door opening. */
	USoundBase* ExitKey() const { return ExitKeySound; }
	USoundBase* ExitDenied() const { return ExitDeniedSound; }
	USoundBase* ExitOpen() const { return ExitOpenSound; }
	/** True when every surface material came from the project's own assets. */
	bool IsComplete() const { return bComplete; }

	/** Asset name of a surface's material instance, e.g. MI_YRWallpaper. */
	static FString MaterialName(yr::mesh::Surface S);

private:
	UPROPERTY() TArray<TObjectPtr<UMaterialInterface>> Surfaces;
	UPROPERTY() TObjectPtr<USoundBase> Hum;
	UPROPERTY() TObjectPtr<USoundBase> Room;
	UPROPERTY() TObjectPtr<USoundBase> DripSound;
	UPROPERTY() TObjectPtr<USoundBase> FlickerSound;
	UPROPERTY() TObjectPtr<USoundBase> ExitKeySound;
	UPROPERTY() TObjectPtr<USoundBase> ExitDeniedSound;
	UPROPERTY() TObjectPtr<USoundBase> ExitOpenSound;
	bool bComplete = false;
};
