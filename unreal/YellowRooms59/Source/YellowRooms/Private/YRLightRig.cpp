#include "YRLightRig.h"

#include "Components/RectLightComponent.h"

AYRLightRig::AYRLightRig()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Movable);
}

void AYRLightRig::CreatePool(int32 Count, int32 Shadowed, float RadiusCm)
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
		L->SetSourceWidth(110.f);
		L->SetSourceHeight(50.f);
		L->SetBarnDoorAngle(88.f);
		L->SetBarnDoorLength(4.f);
		L->SetAttenuationRadius(RadiusCm);
		L->SetCastShadows(K < ShadowedCount);
		L->SetVisibility(false);
		L->RegisterComponent();
		Lights.Add(L);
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

int32 AYRLightRig::NumOn() const
{
	int32 N = 0;
	for (const URectLightComponent* L : Lights) N += L && L->IsVisible();
	return N;
}
