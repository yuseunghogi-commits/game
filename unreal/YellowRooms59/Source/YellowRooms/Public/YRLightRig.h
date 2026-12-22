// The pool of real rect lights. The world subsystem assigns them every quarter second to the
// troffers that matter most (yr::AssignLights): only a shadow-casting light may reach past a wall;
// an unshadowed one is cut to its troffer's leak-free radius. Every other troffer is lit by its
// emissive lens and the ambient fill alone.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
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
	/** Create `Count` lights, the first `Shadowed` of them casting shadows; SourceCm: a lamp's length and width. Call once. */
	void CreatePool(int32 Count, int32 Shadowed, float RadiusCm, const FVector2D& SourceCm);
	int32 Num() const { return Lights.Num(); }
	int32 NumShadowed() const { return ShadowedCount; }
	/** Place light `K` on a troffer (centre, cm), or switch it off when `bOn` is false. */
	void SetLight(int32 K, bool bOn, const FVector& Where, float RadiusCm, float Lumens, const FLinearColor& Colour, bool bAlongX);
	/** Even fill from two unshadowed directional lights (created once; Lux 0 creates none). */
	void CreateAmbient(float Lux, const FLinearColor& Colour);
	/**
	 * Place the floor-bounce companion of light `K` (an upward spot light at `Where`), or switch it off.
	 * Half angles in degrees. It casts no shadow: its cone must stay clear of walls (yr::BounceFor).
	 */
	void SetBounce(int32 K, bool bOn, const FVector& Where, float InnerDeg, float OuterDeg, float RadiusCm, float Candela, const FLinearColor& Colour);
	int32 NumOn() const;

private:
	UPROPERTY() TArray<TObjectPtr<URectLightComponent>> Lights;
	UPROPERTY() TArray<TObjectPtr<USpotLightComponent>> Bounce;
	UPROPERTY() TArray<TObjectPtr<UDirectionalLightComponent>> Ambient;
	int32 ShadowedCount = 0;
};
