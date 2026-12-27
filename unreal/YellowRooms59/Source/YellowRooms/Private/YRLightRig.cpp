#include "YRLightRig.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/SpotLightComponent.h"

AYRLightRig::AYRLightRig()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent->SetMobility(EComponentMobility::Movable);
}

void AYRLightRig::CreatePool(int32 Count, int32 Shadowed, float RadiusCm, const FVector2D& SourceCm, const FYRRealLamps& InReal)
{
	if (Lights.Num()) return;
	Real = InReal;
	ShadowedCount = Real.bOn ? Count : FMath::Clamp(Shadowed, 0, Count);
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

		// the floor bounce: an unshadowed cone facing up (pitch +90 points +X up), as wide at the
		// ceiling as the troffer's leak-free reach and narrower below (UpdateLights). In candela, a
		// spot light's brightness does not depend on its cone angle.
		USpotLightComponent* B = NewObject<USpotLightComponent>(this);
		B->SetupAttachment(RootComponent);
		B->SetMobility(EComponentMobility::Movable);
		B->SetIntensityUnits(ELightUnits::Candelas);
		B->SetAttenuationRadius(RadiusCm);
		B->SetCastShadows(Real.bOn);
		if (!Real.bOn) B->SetSpecularScale(0.f);
		B->SetVisibility(false);
		B->RegisterComponent();
		Bounce.Add(B);
	}
	Slots.SetNum(Count);
}

void AYRLightRig::Apply(int32 K)
{
	const FSlot& S = Slots[K];
	const bool bLit = S.Share > 0.004f;
	URectLightComponent* L = Lights[K];
	if (S.bLight && bLit) L->SetIntensity(S.Lumens * S.Share);
	if (L->IsVisible() != (S.bLight && bLit)) L->SetVisibility(S.bLight && bLit);
	USpotLightComponent* B = Bounce[K];
	if (S.bBounce && bLit) B->SetIntensity(S.Candela * S.Share);
	if (B->IsVisible() != (S.bBounce && bLit)) B->SetVisibility(S.bBounce && bLit);
}

void AYRLightRig::SetShare(int32 K, float Share)
{
	if (!Slots.IsValidIndex(K) || Slots[K].Share == Share) return;
	Slots[K].Share = Share;
	Apply(K);
}

void AYRLightRig::SetLight(int32 K, bool bOn, const FVector& Where, float RadiusCm, float Lumens, const FLinearColor& Colour, float TurnDeg, bool bSideways, bool bGlass)
{
	if (!Lights.IsValidIndex(K)) return;
	URectLightComponent* L = Lights[K];
	RadiusCm = ReachCm(RadiusCm);
	if (Real.bOn) Lumens *= Real.Gain;
	Slots[K].bLight = bOn;
	Slots[K].bWindow = bSideways;
	Slots[K].Lumens = Lumens;
	if (Real.bOn) PlaceUpward(K, Where, RadiusCm, bOn && bGlass ? Lumens * Real.Up : 0.f, Colour);
	if (!bOn) { Apply(K); return; }
	// a rect light emits along its +X: pitch -90 points it down. Its width (the long side) lies along
	// local Y, which yaw 0 leaves on world Y (a quarter turn on from +X).
	L->SetWorldLocationAndRotation(Where, bSideways ? FRotator(0.f, TurnDeg, 0.f) : FRotator(-90.f, TurnDeg - 90.f, 0.f));
	L->SetAttenuationRadius(RadiusCm);
	L->SetLightColor(Colour);
	Apply(K);
}

void AYRLightRig::Nearest(const FVector& Eye, int32 Count, float WithinCm, TArray<FBurning>& Out) const
{
	Out.Reset();
	for (int32 K = 0; K < Slots.Num(); ++K)
	{
		if (!Slots[K].bLight || Slots[K].bWindow) continue;
		const FVector At = Lights[K]->GetComponentLocation();
		if (FVector::DistSquared(At, Eye) < FMath::Square(static_cast<double>(WithinCm))) Out.Add({K, At, Slots[K].Share});
	}
	Out.Sort([&Eye](const FBurning& A, const FBurning& B) { return FVector::DistSquared(A.Where, Eye) < FVector::DistSquared(B.Where, Eye); });
	if (Out.Num() > Count) Out.SetNum(Count);
}

void AYRLightRig::PlaceUpward(int32 K, const FVector& Where, float RadiusCm, float Lumens, const FLinearColor& Colour)
{
	// as wide as a spot light gets, and falling off to its edge about as the square of the cosine: 1.5 / pi candela a lumen
	Slots[K].Candela = static_cast<float>(Lumens * 1.5 / UE_DOUBLE_PI * RectLightGain);
	Slots[K].bBounce = Slots[K].Candela > 0.f;
	if (!Slots[K].bBounce) return;
	USpotLightComponent* L = Bounce[K];
	L->SetWorldLocationAndRotation(Where + FVector(0.0, 0.0, Real.UpCm), FRotator(90.f, 0.f, 0.f));
	if (L->OuterConeAngle != 80.f) { L->InnerConeAngle = 1.f; L->OuterConeAngle = 80.f; L->MarkRenderStateDirty(); }
	L->SetSourceRadius(FMath::Max(6.f, 0.4f * Lights[K]->SourceWidth)); // as wide as the lamp: its own metal hides little of it
	L->SetAttenuationRadius(RadiusCm);
	L->SetLightColor(Colour);
}

void AYRLightRig::SetSource(int32 K, const FVector2D& SourceCm)
{
	if (!Lights.IsValidIndex(K)) return;
	URectLightComponent* L = Lights[K];
	const float W = static_cast<float>(SourceCm.X), H = static_cast<float>(SourceCm.Y);
	if (L->SourceWidth != W) L->SetSourceWidth(W);
	if (L->SourceHeight != H) L->SetSourceHeight(H);
}

void AYRLightRig::SetBounce(int32 K, bool bOn, const FVector& Where, float InnerDeg, float OuterDeg, float RadiusCm, float Candela, const FLinearColor& Colour)
{
	if (!Bounce.IsValidIndex(K) || Real.bOn) return;
	USpotLightComponent* L = Bounce[K];
	Slots[K].bBounce = bOn && Candela > 0.f;
	Slots[K].Candela = Candela;
	if (!Slots[K].bBounce) { Apply(K); return; }
	L->SetWorldLocationAndRotation(Where, FRotator(90.f, 0.f, 0.f));
	if (!FMath::IsNearlyEqual(L->OuterConeAngle, OuterDeg, 0.01f) || !FMath::IsNearlyEqual(L->InnerConeAngle, InnerDeg, 0.01f))
	{
		L->InnerConeAngle = InnerDeg;
		L->OuterConeAngle = OuterDeg;
		L->MarkRenderStateDirty();
	}
	L->SetAttenuationRadius(RadiusCm);
	L->SetLightColor(Colour);
	Apply(K);
}

void AYRLightRig::CreateAmbient(float Lux, const FLinearColor& Colour, bool bAnyAngle)
{
	if (Real.bOn) Lux *= Real.Fill;
	if (Ambient.Num() || Lux <= 0.f) return;
	// A directional light shines along its +X. Vert and Side are the parts of Lux that fall on
	// floor/ceiling and across.
	AmbientColour = Colour;
	struct FAmbientDir { float Vert, Side, Yaw; };
	TArray<FAmbientDir> Dirs;
	if (bAnyAngle)
		// three from all round: a wall gets between 0.6 and 0.7 of Lux whichever way it faces
		Dirs = {{-1.f, 0.7f, 0.f}, {0.8f, 0.7f, 120.f}, {0.f, 0.7f, 240.f}};
	else
		// Every flat surface faces along an axis, so two lights on opposite diagonals reach all six
		// directions, each direction from one light only: the first lights floors and the walls facing
		// -X and -Y, the second ceilings and the walls facing +X and +Y.
		Dirs = {{-1.f, 0.7f, 45.f}, {0.8f, 0.7f, 225.f}};
	for (const FAmbientDir& D : Dirs)
	{
		UDirectionalLightComponent* L = NewObject<UDirectionalLightComponent>(this);
		L->SetupAttachment(RootComponent);
		L->SetMobility(EComponentMobility::Movable);
		L->SetWorldRotation(FRotator(FMath::RadiansToDegrees(FMath::Atan2(D.Vert, D.Side)), D.Yaw, 0.f));
		AmbientShare.Add(FMath::Sqrt(D.Vert * D.Vert + D.Side * D.Side));
		L->SetIntensity(Lux * AmbientShare.Last());
		L->SetLightColor(Colour);
		L->SetCastShadows(false);
		L->SetSpecularScale(0.f);
		L->SetAtmosphereSunLight(false);
		L->RegisterComponent();
		Ambient.Add(L);
	}
}

void AYRLightRig::SetAmbient(float Lux, const FLinearColor& Colour)
{
	if (Real.bOn) Lux *= Real.Fill;
	for (int32 K = 0; K < Ambient.Num(); ++K)
	{
		if (!Ambient[K]) continue;
		const float Wanted = Lux * AmbientShare[K];
		if (!FMath::IsNearlyEqual(Ambient[K]->Intensity, Wanted, 0.01f)) Ambient[K]->SetIntensity(Wanted);
		if (AmbientColour != Colour) Ambient[K]->SetLightColor(Colour);
	}
	AmbientColour = Colour;
}

int32 AYRLightRig::NumOn() const
{
	int32 N = 0;
	for (const URectLightComponent* L : Lights) N += L && L->IsVisible();
	return N;
}
