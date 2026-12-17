// Tunables of the Level 0 game layer (Project Settings > Game > Yellow Rooms; Config/DefaultGame.ini).
#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "YRSettings.generated.h"

UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Yellow Rooms"))
class YELLOWROOMS_API UYRSettings : public UDeveloperSettings
{
	GENERATED_BODY()
public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** World seed (Level 0 default). */
	UPROPERTY(Config, EditAnywhere, Category = "World") int32 Seed = 20190513;
	/** Generation time budget per frame (ms); the director's job runs in slices within it. */
	UPROPERTY(Config, EditAnywhere, Category = "World", meta = (ClampMin = "0.5", ClampMax = "8")) float GenerationBudgetMs = 2.f;
	/** Region actors (re)built per frame at most by streaming (commits rebuild on their own). */
	UPROPERTY(Config, EditAnywhere, Category = "World", meta = (ClampMin = "1", ClampMax = "8")) int32 BuildsPerFrame = 1;
	/** Regions this close to a spawn or load point are built before the player arrives (m). */
	UPROPERTY(Config, EditAnywhere, Category = "World") float PrepareRadiusM = 8.f;

	/** Rect lights given to the nearest lit troffers (the rest are emissive + Lumen only). */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting", meta = (ClampMin = "0", ClampMax = "128")) int32 LightBudget = 40;
	/** Of those, how many cast shadows; only a shadowed light may reach past a wall. */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting", meta = (ClampMin = "0", ClampMax = "128")) int32 ShadowedLights = 24;
	/** Attenuation radius of a pool light (cm). */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting") float LightRadiusCm = 700.f;
	/** An unshadowed light cut shorter than this would not reach the floor and is not used (cm). */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting") float MinUnshadowedRadiusCm = 300.f;
	/** Leak-free radius computations per frame. */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting", meta = (ClampMin = "1", ClampMax = "64")) int32 LeakChecksPerFrame = 6;
	/** Luminous flux of a full-brightness troffer light (lm). A 2 x 4 ft troffer is about 3000-4500 lm. */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting") float TrofferLumens = 3200.f;
	/** Fixed exposure (EV100): no eye adaptation, an ordinary office interior is around 7-8. */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting") float ExposureEV100 = 7.5f;

	/** Movement speeds (cm/s). */
	UPROPERTY(Config, EditAnywhere, Category = "Player") float WalkSpeed = 150.f;
	UPROPERTY(Config, EditAnywhere, Category = "Player") float RunSpeed = 340.f;
	UPROPERTY(Config, EditAnywhere, Category = "Player") float CrouchSpeed = 85.f;
	UPROPERTY(Config, EditAnywhere, Category = "Player") float MouseSensitivity = 0.35f;

	/**
	 * Reverse every triangle when uploading meshes. Off by default: yr::mesh produces Unreal-frame
	 * triangles whose (B-A)x(C-A) points along the normal. Only if the first build shows surfaces
	 * from behind (walls invisible from inside rooms) is the engine's convention the other one.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Rendering") bool bFlipWinding = false;

	/** Assets made by Content/Python/yr_setup.py; missing ones fall back to engine materials. */
	UPROPERTY(Config, EditAnywhere, Category = "Assets") FString AssetRoot = TEXT("/Game/YellowRooms");

	static const UYRSettings& Get() { return *GetDefault<UYRSettings>(); }
};
