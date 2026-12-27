// The pool of real rect lights. The world subsystem assigns them every quarter second to the
// troffers that matter most (yr::AssignLights): only a shadow-casting light may reach past a wall;
// an unshadowed one is cut to its troffer's leak-free radius. Every other troffer is lit by its
// emissive lens and the ambient fill alone.
// With real light (YRRealLight.h) every one of them casts shadows and reaches further, the bounce
// companions are not needed, and those of lamps with a glass shade light upwards instead.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "YRRealLight.h"
#include "YRLightRig.generated.h"

class URectLightComponent;
class USpotLightComponent;
class UDirectionalLightComponent;

UCLASS(NotPlaceable)
class YELLOWROOMS_API AYRLightRig : public AActor
{
	GENERATED_BODY()
public:
	AYRLightRig();
	/** Create `Count` lights, the first `Shadowed` of them casting shadows (all, with real light); SourceCm: a lamp's length and width. Call once, before anything else. */
	void CreatePool(int32 Count, int32 Shadowed, float RadiusCm, const FVector2D& SourceCm, const FYRRealLamps& InReal = FYRRealLamps());
	int32 Num() const { return Lights.Num(); }
	int32 NumShadowed() const { return ShadowedCount; }
	bool IsReal() const { return Real.bOn; }
	/** How far lamps reach that were asked to reach this far. */
	float ReachCm(float RadiusCm) const { return Real.bOn ? RadiusCm * Real.Reach : RadiusCm; }
	/**
	 * Place light `K` on a lamp (centre, cm; TurnDeg: the way its length runs, from +X towards +Y), or switch it off when `bOn` is false.
	 * bSideways: it is a window; it shines along TurnDeg instead of down, its length lies along the wall and its width stands up.
	 * bGlass: it has a shade of glass and lights the ceiling as well; only with real light, else the bounce companion does.
	 */
	void SetLight(int32 K, bool bOn, const FVector& Where, float RadiusCm, float Lumens, const FLinearColor& Colour, float TurnDeg, bool bSideways = false, bool bGlass = false);
	/**
	 * Even fill from unshadowed directional lights (created once; Lux 0 creates none): two where every wall
	 * runs along an axis, three where walls stand at any angle.
	 */
	void CreateAmbient(float Lux, const FLinearColor& Colour, bool bAnyAngle = false);
	/** Another strength and colour for it, once created. Cheap when nothing changed. */
	void SetAmbient(float Lux, const FLinearColor& Colour);
	/**
	 * Place the floor-bounce companion of light `K` (an upward spot light at `Where`), or switch it off.
	 * Half angles in degrees. It casts no shadow: its cone must stay clear of walls (yr::BounceFor).
	 */
	void SetBounce(int32 K, bool bOn, const FVector& Where, float InnerDeg, float OuterDeg, float RadiusCm, float Candela, const FLinearColor& Colour);
	/** How much of its full light the lamp that light `K` stands for gives off this moment (0 to 1); its companion follows. Cheap when nothing changed. */
	void SetShare(int32 K, float Share);
	/** How large the lamp is that light `K` stands for (cm: its length and width). Cheap when nothing changed. */
	void SetSource(int32 K, const FVector2D& SourceCm);
	int32 NumOn() const;
	/** A lamp that burns, and how strongly just now. */
	struct FBurning { int32 Slot = -1; FVector Where = FVector::ZeroVector; float Share = 0.f; };
	/** The lamps nearest to `Eye` that some light stands for, at most `Count`, none further than WithinCm; those that are off for a moment as well (Share 0), windows not. */
	void Nearest(const FVector& Eye, int32 Count, float WithinCm, TArray<FBurning>& Out) const;

	/**
	 * How much brighter a rect light set in lumens showed in UE 5.9 than lumens / pi in candela. Fitted
	 * to a screenshot: 2.6 in all, of which 1.25 is taken to be exposure, the same for every light.
	 * The bounce is a spot light set in candela; this keeps it level with the lamps. An estimate
	 * until seen in UE: if ceilings come out too bright or too dark, change Bounce Fraction.
	 */
	static constexpr double RectLightGain = 2.6 / 1.25;

private:
	UPROPERTY() TArray<TObjectPtr<URectLightComponent>> Lights;
	UPROPERTY() TArray<TObjectPtr<USpotLightComponent>> Bounce;
	UPROPERTY() TArray<TObjectPtr<UDirectionalLightComponent>> Ambient;
	TArray<float> AmbientShare; // what each of them gives, for a Lux of 1
	FLinearColor AmbientColour = FLinearColor::White;
	int32 ShadowedCount = 0;

	/** Light `K` and its companion at full brightness, and how much of that shows. */
	struct FSlot { bool bLight = false, bBounce = false, bWindow = false; float Lumens = 0.f, Candela = 0.f, Share = 1.f; };
	TArray<FSlot> Slots;
	FYRRealLamps Real;
	void Apply(int32 K);
	void PlaceUpward(int32 K, const FVector& Where, float RadiusCm, float Lumens, const FLinearColor& Colour);
};
