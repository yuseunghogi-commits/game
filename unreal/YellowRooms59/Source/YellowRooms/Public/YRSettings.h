// Tunables of the game layer (Project Settings > Game > Yellow Rooms; Config/DefaultGame.ini).
#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "YRSettings.generated.h"

/** Which level Play starts in. */
UENUM()
enum class EYRStartLevel : uint8
{
	Level0 UMETA(DisplayName = "Level 0"),
	Level1 UMETA(DisplayName = "Level 1"),
	Level2 UMETA(DisplayName = "Level 2"),
	Level3 UMETA(DisplayName = "Level 3"),
	Level4 UMETA(DisplayName = "Level 4"),
	Level5 UMETA(DisplayName = "Level 5"),
	Level6 UMETA(DisplayName = "Level 6"),
	Level7 UMETA(DisplayName = "Level 7"),
	Level8 UMETA(DisplayName = "Level 8"),
	Level9 UMETA(DisplayName = "Level 9"),
	Level10 UMETA(DisplayName = "Level 10"),
	Level11 UMETA(DisplayName = "Level 11"),
	Level12 UMETA(DisplayName = "Level 12"),
	Level13 UMETA(DisplayName = "Level 13"),
	Level0_5 UMETA(DisplayName = "Level 0.5") // last, as in YRPlanKinds
};

/** Light that is followed from surface to surface with traced rays, or stand-ins for it (YRRealLight.h). */
UENUM()
enum class EYRRealLight : uint8
{
	Auto UMETA(DisplayName = "Where the graphics card can"),
	Always UMETA(DisplayName = "Always"),
	Never UMETA(DisplayName = "Never")
};

/** How the lamps of one of the later levels light it. What each value does is told at Level 2's. */
USTRUCT()
struct FYRPlanLighting
{
	GENERATED_BODY()
	FYRPlanLighting() = default;
	FYRPlanLighting(float InLumens, float InAmbient, float InBounce, float InRadius = 900.f, float InMin = 200.f, float InRealGain = 1.f, float InRealFill = 0.35f, float InRealStops = 0.f)
		: Lumens(InLumens), AmbientLux(InAmbient), BounceFraction(InBounce), RadiusCm(InRadius), MinUnshadowedRadiusCm(InMin), RealGain(InRealGain), RealFill(InRealFill), RealStops(InRealStops) {}

	/** Luminous flux of a full-brightness lamp (lm). */
	UPROPERTY(EditAnywhere, Category = "Lighting") float Lumens = 3200.f;
	/** Even light everywhere (lux). */
	UPROPERTY(EditAnywhere, Category = "Lighting", meta = (ClampMin = "0", ClampMax = "400")) float AmbientLux = 45.f;
	/** Light the floor sends back up, as a fraction of the lamp's flux. */
	UPROPERTY(EditAnywhere, Category = "Lighting", meta = (ClampMin = "0", ClampMax = "1")) float BounceFraction = 0.35f;
	/** Attenuation radius of a pool light (cm). */
	UPROPERTY(EditAnywhere, Category = "Lighting", meta = (ClampMin = "300", ClampMax = "1600")) float RadiusCm = 900.f;
	/** An unshadowed light cut shorter than this is not used (cm). */
	UPROPERTY(EditAnywhere, Category = "Lighting") float MinUnshadowedRadiusCm = 200.f;
	/** With real light: a lamp's flux against Lumens, and the even light against AmbientLux. */
	UPROPERTY(EditAnywhere, Category = "Lighting") float RealGain = 1.f;
	UPROPERTY(EditAnywhere, Category = "Lighting") float RealFill = 0.35f;
	/** With real light: the camera takes this much less in (stops), where daylight reaches farther than its stand-ins do. */
	UPROPERTY(EditAnywhere, Category = "Lighting", meta = (ClampMin = "-3", ClampMax = "3")) float RealStops = 0.f;
};

UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Yellow Rooms"))
class YELLOWROOMS_API UYRSettings : public UDeveloperSettings
{
	GENERATED_BODY()
public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** The level Play starts in. Level 0's way out leads to Level 0.5, that one's to Level 1, and so on; the last leads back to Level 0. */
	UPROPERTY(Config, EditAnywhere, Category = "World") EYRStartLevel StartLevel = EYRStartLevel::Level0;
	/** World seed. */
	UPROPERTY(Config, EditAnywhere, Category = "World") int32 Seed = 20190513;
	/** Generation time budget per frame (ms); the director's job runs in slices within it. */
	UPROPERTY(Config, EditAnywhere, Category = "World", meta = (ClampMin = "0.5", ClampMax = "8")) float GenerationBudgetMs = 2.f;
	/** Region actors (re)built per frame at most by streaming (commits rebuild on their own). */
	UPROPERTY(Config, EditAnywhere, Category = "World", meta = (ClampMin = "1", ClampMax = "8")) int32 BuildsPerFrame = 1;
	/** Regions this close to a spawn or load point are built before the player arrives (m). */
	UPROPERTY(Config, EditAnywhere, Category = "World") float PrepareRadiusM = 8.f;

	/** Rect lights given to the nearest lit troffers (the rest show only their glowing lens). */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting", meta = (ClampMin = "0", ClampMax = "128")) int32 LightBudget = 40;
	/** Of those, how many cast shadows; only a shadowed light may reach past a wall. */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting", meta = (ClampMin = "0", ClampMax = "128")) int32 ShadowedLights = 24;
	/**
	 * Real light (YRRealLight.h): Lumen with traced rays, shadows from every lamp, reflections. It needs a graphics card that
	 * can trace rays (and "Support Hardware Ray Tracing", which Config/DefaultEngine.ini turns on). Elsewhere, and with Never,
	 * BounceFraction and AmbientLux stand in for it, and only ShadowedLights of the lamps cast shadows. The log says which. Next Play.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting") EYRRealLight RealLight = EYRRealLight::Auto;
	/** Lamps that give light at once when light is real; all of them cast shadows (instead of LightBudget and ShadowedLights). */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting", meta = (ClampMin = "8", ClampMax = "256")) int32 RealLightBudget = 96;
	/** With real light: a troffer's flux against TrofferLumens, and the even light against AmbientLux. Set in the offline preview. */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting") float TrofferRealGain = 0.54f;
	UPROPERTY(Config, EditAnywhere, Category = "Lighting") float RealFill = 0.35f;
	/** Attenuation radius of a pool light (cm), at most 700. Shorter is cheaper: every pixel within it is shaded. */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting", meta = (ClampMin = "300", ClampMax = "700")) float LightRadiusCm = 600.f;
	/** An unshadowed light cut shorter than this would not reach the floor and is not used (cm). */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting") float MinUnshadowedRadiusCm = 300.f;
	/** Troffers per frame whose leak-free radius and lit floor are worked out ahead of need. */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting", meta = (ClampMin = "1", ClampMax = "64")) int32 LeakChecksPerFrame = 6;
	/** Luminous flux of a full-brightness troffer light (lm). A 2 x 4 ft troffer is about 3000-4500 lm. */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting") float TrofferLumens = 3200.f;
	/** Fixed exposure (EV100): no eye adaptation. 6.5 was chosen on screen in UE 5.9 (7.5 read too dark). */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting") float ExposureEV100 = 6.5f;
	/**
	 * Light the carpet sends back up, as a fraction of the troffer's flux. Each pool light gets a
	 * companion: an unshadowed spot light under the troffer facing up, standing in for the floor
	 * bounce. Its cone never reaches past a wall (yr::BounceFor). Without it the ceiling is black. Not used with real light. 0 turns the companions off.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting", meta = (ClampMin = "0", ClampMax = "1")) float BounceFraction = 0.3f;
	/**
	 * Even light everywhere (lux), so ceilings in narrow corridors and rooms beyond the light pool stay
	 * readable instead of black. Two unshadowed directional lights (one from above, one from below, on opposite
	 * diagonals) stand in for indirect light; with real light only RealFill of it is left. No shadows. 0 turns it off.
	 * It also reaches the unlit section, where it keeps the architecture readable.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting", meta = (ClampMin = "0", ClampMax = "100")) float AmbientLux = 40.f;
	/**
	 * Height of the bounce light above the floor (cm). It emits upward only, so walls below it get
	 * none of its light: at 90 cm that drew a visible line across the walls (second UE 5.9 run).
	 * Kept just above the carpet, where the real bounce comes from.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting") float BounceHeightCm = 10.f;

	// Level 1: bare tubes far apart under a high slab, going out and striking again (Core/YRTube.h). These
	// take the place of the values above there; they were set in the offline preview (Docs/STATUS.md), not
	// yet on screen in UE. The level is dark on purpose: a dull patch under each tube while it burns, and
	// only outlines between them and while it does not.
	/** Luminous flux of a full-brightness tube (lm). */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting (Level 1)") float TubeLumens = 2200.f;
	/** Attenuation radius of a pool light (cm), at most 1100. The tubes hang 8.3 m apart. */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting (Level 1)", meta = (ClampMin = "300", ClampMax = "1100")) float TubeRadiusCm = 1100.f;
	/** Light the concrete floor sends back up, as a fraction of the tube's flux (see BounceFraction). */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting (Level 1)", meta = (ClampMin = "0", ClampMax = "1")) float TubeBounceFraction = 0.25f;
	/** Even light everywhere (lux; see AmbientLux). Decides how much can be made out away from the tubes; 0 is black. */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting (Level 1)", meta = (ClampMin = "0", ClampMax = "400")) float TubeAmbientLux = 40.f;

	/** With real light: a tube's flux against TubeLumens, and the even light against TubeAmbientLux. */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting (Level 1)") float TubeRealGain = 1.19f;
	UPROPERTY(Config, EditAnywhere, Category = "Lighting (Level 1)") float TubeRealFill = 0.55f;

	// Level 2: short tubes under low ceilings in tunnels that turn every which way (set in the offline preview too).
	/** Luminous flux of a full-brightness tube (lm). */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting (Level 2)") float PipeLumens = 3200.f;
	/** Attenuation radius of a pool light (cm). */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting (Level 2)", meta = (ClampMin = "300", ClampMax = "1100")) float PipeRadiusCm = 900.f;
	/** Light the floor sends back up, as a fraction of the tube's flux (see BounceFraction). */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting (Level 2)", meta = (ClampMin = "0", ClampMax = "1")) float PipeBounceFraction = 0.35f;
	/** Even light everywhere (lux; see AmbientLux), from three lights because the walls stand at any angle. All that is left where a district is dark. */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting (Level 2)", meta = (ClampMin = "0", ClampMax = "400")) float PipeAmbientLux = 45.f;
	/** An unshadowed light cut shorter than this is not used (cm): the tunnels are narrower than Level 0's rooms. */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting (Level 2)") float PipeMinUnshadowedRadiusCm = 200.f;
	/** With real light: a tube's flux against PipeLumens, and the even light against PipeAmbientLux. */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting (Level 2)") float PipeRealGain = 0.9f;
	UPROPERTY(Config, EditAnywhere, Category = "Lighting (Level 2)") float PipeRealFill = 0.6f;

	/** Level 3: small warm lamps on the walls and clusters of them in the halls (set in the offline preview). */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting (Level 3)") FYRPlanLighting InnLight = FYRPlanLighting(4000.f, 80.f, 0.4f, 900.f, 200.f, 0.57f, 0.5f);
	/** Level 4: globes in the corridors, and every window a lamp of its own: the sun and the sky come in by it (set in the offline preview). */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting (Level 4)") FYRPlanLighting SchoolLight = FYRPlanLighting(4000.f, 80.f, 0.4f, 900.f, 200.f, 0.75f, 0.65f, 0.5f);
	/** Level 5: panels in the ceiling, and in its last age the sky through the torn roof (set in the offline preview). */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting (Level 5)") FYRPlanLighting MallLight = FYRPlanLighting(6500.f, 80.f, 0.4f, 800.f, 200.f, 0.68f, 0.62f);
	/** Level 6: a night out of doors; street lamps and what comes out of the houses. The even light is the sky's (set in the offline preview). */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting (Level 6)") FYRPlanLighting EstateLight = FYRPlanLighting(14000.f, 48.f, 0.25f, 1400.f, 200.f, 0.68f, 0.65f);
	/** Level 7: windows on one side, a few round lamps, and halls with neither (set in the offline preview). */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting (Level 7)") FYRPlanLighting PoolLight = FYRPlanLighting(6500.f, 56.f, 0.4f, 1200.f, 200.f, 0.7f, 0.55f, 0.65f);
	/** Level 13: a dim, even light in the yards, bulbs in the rooms, and what comes out of the windows (set in the offline preview). */
	UPROPERTY(Config, EditAnywhere, Category = "Lighting (Level 13)") FYRPlanLighting CourtLight = FYRPlanLighting(3000.f, 125.f, 0.3f, 1100.f, 200.f, 1.1f, 0.6f);

	/** What lives in Levels 1 to 6: Smilers, Hounds, Skin-Stealers and Facelings (after the Backrooms Wiki, see CREDITS.md). Off: the levels are empty. At any time. */
	UPROPERTY(Config, EditAnywhere, Category = "Creatures") bool bCreatures = true;

	/** Eye height above the floor, standing and crouched (cm). Next Play. */
	UPROPERTY(Config, EditAnywhere, Category = "Player", meta = (ClampMin = "110", ClampMax = "175")) float EyeHeightCm = 145.f;
	UPROPERTY(Config, EditAnywhere, Category = "Player", meta = (ClampMin = "60", ClampMax = "105")) float CrouchEyeHeightCm = 95.f;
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
