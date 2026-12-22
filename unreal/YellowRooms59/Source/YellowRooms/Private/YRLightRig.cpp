#include "YRLightRig.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/RectLightComponent.h"

AYRLightRig::AYRLightRig()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Movable);
}

void AYRLightRig::CreatePool(int32 Count, int32 Shadowed, float RadiusCm, const FVector2D& SourceCm)
{
	if (Lights.Num()) return;
	ShadowedCount = FMath::Clamp(Shadowed, 0, Count);
	for (int32 K = 0; K < Count; ++K)
	{
		// created once for the whole session; reassigned, never destroyed
		URectLightComponent* L = NewObject<URectLightComponent>(this);
		L->SetupAttachment(RootComponent);
		L->SetMobility(EComponentMobility::Movable);
		L->SetIntensityUnits(ELightUnits::Lumens);
		L->SetSourceWidth(static_cast<float>(SourceCm.X));
		L->SetSourceHeight(static_cast<float>(SourceCm.Y));
		L->SetBarnDoorAngle(88.f);
		L->SetBarnDoorLength(4.f);
		L->SetAttenuationRadius(RadiusCm);
		L->SetCastShadows(K < ShadowedCount);
		L->SetVisibility(false);
		L->RegisterComponent();
		Lights.Add(L);

		// the floor bounce: a broad, soft, unshadowed patch facing up. Barn doors fully open (angle 90,
		// length 0): at angle 0 they would collimate it into a beam with a hard edge on the walls.
		// Its radius is held to the troffer's leak-free reach (UpdateLights).
		URectLightComponent* B = NewObject<URectLightComponent>(this);
		B->SetupAttachment(RootComponent);
		B->SetMobility(EComponentMobility::Movable);
		B->SetIntensityUnits(ELightUnits::Lumens);
		B->SetSourceWidth(240.f);
		B->SetSourceHeight(160.f);
		B->SetBarnDoorAngle(90.f);
		B->SetBarnDoorLength(0.f);
		B->SetAttenuationRadius(RadiusCm);
		B->SetCastShadows(false);
		B->SetSpecularScale(0.f);
		B->SetVisibility(false);
		B->RegisterComponent();
		Bounce.Add(B);
	}
}

void AYRLightRig::SetLight(int32 K, bool bOn, const FVector& Where, float RadiusCm, float Lumens, const FLinearColor& Colour, bool bAlongX)
{
	if (!Lights.IsValidIndex(K)) return;
	URectLightComponent* L = Lights[K];
	if (!bOn) { if (L->IsVisible()) L->SetVisibility(false); return; }
	// a rect light emits along its +X: pitch -90 points it down. Its width (the long side) lies along
	// local Y, which yaw 0 leaves on world Y and yaw 90 turns onto world X.
	L->SetWorldLocationAndRotation(Where, FRotator(-90.f, bAlongX ? 90.f : 0.f, 0.f));
	L->SetAttenuationRadius(RadiusCm);
	L->SetIntensity(Lumens);
	L->SetLightColor(Colour);
	if (!L->IsVisible()) L->SetVisibility(true);
}

void AYRLightRig::SetBounce(int32 K, bool bOn, const FVector& Where, float RadiusCm, float Lumens, const FLinearColor& Colour, bool bAlongX)
{
	if (!Bounce.IsValidIndex(K)) return;
	URectLightComponent* L = Bounce[K];
	if (!bOn || Lumens <= 0.f) { if (L->IsVisible()) L->SetVisibility(false); return; }
	// pitch +90 points +X up; the long side follows the troffer as in SetLight
	L->SetWorldLocationAndRotation(Where, FRotator(90.f, bAlongX ? 90.f : 0.f, 0.f));
	L->SetAttenuationRadius(RadiusCm);
	L->SetIntensity(Lumens);
	L->SetLightColor(Colour);
	if (!L->IsVisible()) L->SetVisibility(true);
}

void AYRLightRig::CreateAmbient(float Lux, const FLinearColor& Colour)
{
	if (Ambient.Num() || Lux <= 0.f) return;
	// A directional light shines along its +X. Every flat surface here faces along an axis, so two
	// lights on opposite diagonals reach all six directions, each direction from one light only:
	// the first lights floors and the walls facing -X and -Y, the second ceilings and the walls
	// facing +X and +Y. Vert and Side are the parts of Lux that fall on floor/ceiling and across.
	struct FAmbientDir { float Vert, Side, Yaw; };
	const FAmbientDir Dirs[] = {{-1.f, 0.7f, 45.f}, {0.8f, 0.7f, 225.f}};
	for (const FAmbientDir& D : Dirs)
	{
		UDirectionalLightComponent* L = NewObject<UDirectionalLightComponent>(this);
		L->SetupAttachment(RootComponent);
		L->SetMobility(EComponentMobility::Movable);
		L->SetWorldRotation(FRotator(FMath::RadiansToDegrees(FMath::Atan2(D.Vert, D.Side)), D.Yaw, 0.f));
		L->SetIntensity(Lux * FMath::Sqrt(D.Vert * D.Vert + D.Side * D.Side));
		L->SetLightColor(Colour);
		L->SetCastShadows(false);
		L->SetSpecularScale(0.f);
		L->SetAtmosphereSunLight(false);
		L->RegisterComponent();
		Ambient.Add(L);
	}
}

int32 AYRLightRig::NumOn() const
{
	int32 N = 0;
	for (const URectLightComponent* L : Lights) N += L && L->IsVisible();
	return N;
}
