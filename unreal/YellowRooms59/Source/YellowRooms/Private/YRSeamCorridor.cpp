#include "YRSeamCorridor.h"

#include "Components/RectLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "YRCollisionSet.h"
#include "YRConvert.h"
#include "YRLightRig.h"
#include "YRMaterialLibrary.h"
#include "YRSettings.h"
#include "YRUpload.h"
#include "Core/YRLightField.h"
#include "Core/YRLighting.h"
#include "Core/YRSeam.h"
#include "Mesh/YRRegionMesh.h"

namespace
{
	constexpr int32 kLamps = 3;
	/** Level 0.5 is seen through a slower camera than Level 0 (UYRDriftLevel): so much brighter does its mist have to be here to look the same. */
	constexpr float kMistHere = 1.87f;
	constexpr float kMistLumens = 800.f; // through the end and from both sides of where the walls stop
}

AYRSeamCorridor::AYRSeamCorridor()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Movable);
	RootComponent = Root;
	Surfaces = YRUpload::MakeMesh(this, TEXT("Surfaces"), Root);
	Mist = YRUpload::MakeMesh(this, TEXT("Mist"), Root);
	Mist->SetCastShadow(false);
	Collision = YRUpload::MakeCollision(this, TEXT("Collision"), Root);
	for (int32 K = 0; K <= kLamps; ++K)
	{
		URectLightComponent* L = CreateDefaultSubobject<URectLightComponent>(*FString::Printf(TEXT("Lamp%d"), K));
		L->SetupAttachment(Root);
		L->SetMobility(EComponentMobility::Movable);
		L->SetIntensityUnits(ELightUnits::Lumens);
		L->SetBarnDoorAngle(88.f);
		L->SetBarnDoorLength(4.f);
		L->SetCastShadows(K < kLamps);
		L->SetVisibility(false);
		Lamps.Add(L);
		if (K == kLamps) break;
		USpotLightComponent* B = CreateDefaultSubobject<USpotLightComponent>(*FString::Printf(TEXT("Bounce%d"), K));
		B->SetupAttachment(Root);
		B->SetMobility(EComponentMobility::Movable);
		B->SetIntensityUnits(ELightUnits::Candelas);
		B->SetCastShadows(false);
		B->SetSpecularScale(0.f);
		B->SetVisibility(false);
		Bounce.Add(B);
	}
}

int32 AYRSeamCorridor::NumCollisionBoxes() const { return Collision->NumBoxes(); }

void AYRSeamCorridor::Build(const yr::World& World, const UYRMaterialLibrary* Library)
{
	const yr::mesh::SeamBuild Built = yr::mesh::BuildSeam(World);
	YRUpload::ShowPiece(Surfaces, Built.main, Library);
	Collision->SetBoxes(Built.main.collision);
	UMaterialInstanceDynamic* Pale = Library ? Library->Mist() : nullptr;
	if (Pale)
	{
		Pale->SetVectorParameterValue(TEXT("MistColour"), FLinearColor(13.16f, 18.236f, 21.808f) * kMistHere);
		YRUpload::FSection Sec;
		YRUpload::ToSection(Built.mist, Sec);
		YRUpload::ShowSection(Mist, 0, Sec, Pale);
	}
	const UYRSettings& Cfg = UYRSettings::Get();
	const double Height = yr::LevelOf(World).height;
	const bool bReal = YRRealLight::Runs(); // as with the lamps of the level before it (AYRLightRig)
	for (int32 K = 0; K < kLamps && K < static_cast<int32>(Built.lamps.size()); ++K)
	{
		const yr::Fixture& F = Built.lamps[static_cast<size_t>(K)];
		const FLinearColor Colour = FLinearColor::LerpUsingHSV(FLinearColor(1.f, 0.97f, 0.88f), FLinearColor(1.f, 0.90f, 0.72f), static_cast<float>(F.warmth));
		const float Lumens = Cfg.TrofferLumens * static_cast<float>(F.intensity) * (bReal ? Cfg.TrofferRealGain : 1.f);
		URectLightComponent* L = Lamps[K];
		L->SetWorldLocationAndRotation(YRConv::ToUE(F.x, F.z, Height - 0.05), FRotator(-90.f, (F.alongX ? 0.f : 90.f) - 90.f, 0.f));
		L->SetSourceWidth(110.f);
		L->SetSourceHeight(50.f);
		L->SetAttenuationRadius(bReal ? 1000.f : 650.f);
		L->SetLightColor(Colour);
		L->SetIntensity(Lumens);
		// what the carpet sends back up, as with every lamp of the level (UYRWorldSubsystem::UpdateLights)
		USpotLightComponent* B = Bounce[K];
		B->SetWorldLocationAndRotation(YRConv::ToUE(F.x, F.z, Cfg.BounceHeightCm / YRConv::M), FRotator(90.f, 0.f, 0.f));
		B->InnerConeAngle = 12.f;
		B->OuterConeAngle = 38.f;
		B->SetAttenuationRadius(420.f);
		B->SetLightColor(Colour * FLinearColor(1.f, 0.90f, 0.80f));
		B->SetIntensity(bReal ? 0.f : static_cast<float>(Lumens * Cfg.BounceFraction * yr::kBounceCandelaPerLumen * AYRLightRig::RectLightGain));
	}
	// the mist lights the last of it: as much as an opening of that size lets in, and not as far as the room before it
	const yr::SeamLine Line = yr::SeamOf(World);
	const double At = yr::seam::kLong + 0.7; // behind the end of the carpet
	URectLightComponent* In = Lamps[kLamps];
	In->SetWorldLocationAndRotation(YRConv::ToUE(Line.x + Line.dx * At, Line.z + Line.dz * At, Height / 2),
		FRotator(0.f, static_cast<float>(FMath::RadiansToDegrees(FMath::Atan2(-Line.dz, -Line.dx))), 0.f));
	In->SetSourceWidth(static_cast<float>(2 * yr::seam::kHalf * YRConv::M));
	In->SetSourceHeight(static_cast<float>(Height * YRConv::M));
	In->SetAttenuationRadius(1400.f);
	In->SetLightColor(FLinearColor(0.60f, 0.84f, 1.f));
	In->SetIntensity(kMistLumens);
}

void AYRSeamCorridor::Wake(bool bNear)
{
	if (bNear == bAwake) return;
	bAwake = bNear;
	for (URectLightComponent* L : Lamps) if (L) L->SetVisibility(bNear);
	for (USpotLightComponent* B : Bounce) if (B) B->SetVisibility(bNear);
}
