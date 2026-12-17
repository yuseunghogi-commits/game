#include "YRMaterialLibrary.h"

#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundBase.h"
#include "YRSettings.h"

DEFINE_LOG_CATEGORY_STATIC(LogYRMaterials, Log, All);

namespace
{
	/** Stand-in colours (linear) close to the generated textures' averages. */
	FLinearColor FallbackColour(yr::mesh::Surface S)
	{
		using yr::mesh::Surface;
		switch (S)
		{
		case Surface::Wallpaper: return FLinearColor(0.43f, 0.37f, 0.20f);
		case Surface::Baseboard: return FLinearColor(0.55f, 0.50f, 0.40f);
		case Surface::Carpet: return FLinearColor(0.11f, 0.08f, 0.045f);
		case Surface::CeilingTile: return FLinearColor(0.62f, 0.57f, 0.43f);
		case Surface::CeilingGrid: return FLinearColor(0.70f, 0.67f, 0.58f);
		case Surface::HoleDark: return FLinearColor(0.004f, 0.004f, 0.003f);
		case Surface::TrofferHousing: return FLinearColor(0.72f, 0.70f, 0.64f);
		case Surface::TrofferLens: return FLinearColor(1.f, 0.97f, 0.88f);
		default: return FLinearColor::Gray;
		}
	}
}

FString UYRMaterialLibrary::MaterialName(yr::mesh::Surface S) { return FString(TEXT("MI_YR")) + UTF8_TO_TCHAR(yr::mesh::SurfaceName(S)); }

void UYRMaterialLibrary::Load()
{
	const FString Root = UYRSettings::Get().AssetRoot;
	Surfaces.SetNum(yr::mesh::kSurfaces);
	bComplete = true;
	UMaterialInterface* Basic = nullptr;
	for (int32 K = 0; K < yr::mesh::kSurfaces; ++K)
	{
		const yr::mesh::Surface S = static_cast<yr::mesh::Surface>(K);
		const FString Name = MaterialName(S);
		const FString Path = FString::Printf(TEXT("%s/Materials/%s.%s"), *Root, *Name, *Name);
		UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, *Path, nullptr, LOAD_NoWarning | LOAD_Quiet);
		if (!M)
		{
			bComplete = false;
			if (!Basic) Basic = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
			if (Basic)
			{
				UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(Basic, this);
				D->SetVectorParameterValue(TEXT("Color"), FallbackColour(S));
				M = D;
			}
		}
		Surfaces[K] = M;
	}
	if (!bComplete)
		UE_LOG(LogYRMaterials, Warning, TEXT("Yellow Rooms materials not found under %s/Materials: using flat stand-ins. Run Content/Python/yr_setup.py in the editor (see README)."), *Root);
	Hum = LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("%s/Audio/S_YRHumLoop.S_YRHumLoop"), *Root), nullptr, LOAD_NoWarning | LOAD_Quiet);
	FlickerSound = LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("%s/Audio/S_YRFlicker.S_YRFlicker"), *Root), nullptr, LOAD_NoWarning | LOAD_Quiet);
	if (!Hum) UE_LOG(LogYRMaterials, Warning, TEXT("Hum loop not found under %s/Audio: the world will be silent."), *Root);
}

UMaterialInterface* UYRMaterialLibrary::Get(yr::mesh::Surface S) const
{
	const int32 K = static_cast<int32>(S);
	return Surfaces.IsValidIndex(K) ? Surfaces[K].Get() : nullptr;
}
