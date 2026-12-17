// One material per surface kind (yr::mesh::Surface), loaded from the assets that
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
	/** Load everything (game thread; once per world). */
	void Load();
	UMaterialInterface* Get(yr::mesh::Surface S) const;
	USoundBase* HumLoop() const { return Hum; }
	USoundBase* Flicker() const { return FlickerSound; }
	/** True when every surface material came from the project's own assets. */
	bool IsComplete() const { return bComplete; }

	/** Asset name of a surface's material instance, e.g. MI_YRWallpaper. */
	static FString MaterialName(yr::mesh::Surface S);

private:
	UPROPERTY() TArray<TObjectPtr<UMaterialInterface>> Surfaces;
	UPROPERTY() TObjectPtr<USoundBase> Hum;
	UPROPERTY() TObjectPtr<USoundBase> FlickerSound;
	bool bComplete = false;
};
