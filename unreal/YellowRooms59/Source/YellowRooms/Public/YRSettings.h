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

	/**
	 * Rect lights given to the nearest lit troffers (the rest show only their emissive lens). Each
	 * also gets a floor-bounce companion, so the light count on screen is up to twice this. 24 keeps
	 * an integrated GPU near 30 fps (first UE 5.9 runs); a discrete GPU can take 40 or more.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting", meta = (ClampMin = "0", ClampMax = "128")) int32 LightBudget = 24;
	/** Of those, how many cast shadows; only a shadowed light may reach past a wall. Shadows are the dearest part. */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting", meta = (ClampMin = "0", ClampMax = "128")) int32 ShadowedLights = 6;
	/**
	 * Use Lumen for indirect light and reflections. Off by default: in the first UE 5.9 runs it gave the
	 * procedural meshes no indirect light at all (the ceiling stayed black until the bounce lights)
	 * while costing about half the GPU frame on an integrated GPU. Off also skips the hidden Lumen
	 * proxies. Takes effect on the next Play.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting") bool bUseLumen = false;
	/** Attenuation radius of a pool light (cm). */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting") float LightRadiusCm = 700.f;
	/** An unshadowed light cut shorter than this would not reach the floor and is not used (cm). */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting") float MinUnshadowedRadiusCm = 300.f;
	/** Leak-free radius computations per frame. */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting", meta = (ClampMin = "1", ClampMax = "64")) int32 LeakChecksPerFrame = 6;
	/** Luminous flux of a full-brightness troffer light (lm). A 2 x 4 ft troffer is about 3000-4500 lm. */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting") float TrofferLumens = 3200.f;
	/** Fixed exposure (EV100): no eye adaptation. 6.5 was chosen on screen in UE 5.9 (7.5 read too dark). */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting") float ExposureEV100 = 6.5f;
	/**
	 * Light the carpet sends back up, as a fraction of the troffer's flux. Each pool light gets a
	 * companion: an unshadowed rect light under the troffer facing up, standing in for the floor
	 * bounce. It lights the ceiling whether or not Lumen sees the procedural meshes (in the first
	 * UE 5.9 run it did not, and the ceiling was black). 0 turns the companions off.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting", meta = (ClampMin = "0", ClampMax = "1")) float BounceFraction = 0.3f;
	/**
	 * Height of the bounce light above the floor (cm). It emits upward only, so walls below it get
	 * none of its light: at 90 cm that drew a visible line across the walls (second UE 5.9 run).
	 * Kept just above the carpet, where the real bounce comes from.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting") float BounceHeightCm = 10.f;

	/** Movement speeds (cm/s). */
	UPROPERTY(Config, EditAnywhere, Category = "Player") float WalkSpeed = 150.f;
	UPROPERTY(Config, EditAnywhere, Category = "Player") float RunSpeed = 340.f;
	UPROPERTY(Config, EditAnywhere, Category = "Player") float CrouchSpeed = 85.f;
	UPROPERTY(Config, EditAnywhere, Category = "Player") float MouseSensitivity = 0.35f;

	/**
	 * Reverse every triangle when uploading meshes. On: the first UE 5.9 run showed that the engine
	 * draws the opposite face to the one yr::mesh treats as front ((B-A)x(C-A) along the normal in
	 * the Unreal frame). With it off, floors, ceilings and lenses vanish and walls show their far face.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Rendering") bool bFlipWinding = true;

	/** Assets made by Content/Python/yr_setup.py; missing ones fall back to engine materials. */
	UPROPERTY(Config, EditAnywhere, Category = "Assets") FString AssetRoot = TEXT("/Game/YellowRooms");

	static const UYRSettings& Get() { return *GetDefault<UYRSettings>(); }
};
