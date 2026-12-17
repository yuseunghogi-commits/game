// Surface materials for Level 0, made at runtime from procedural textures (no imported art):
// aged pale-yellow wallpaper with a faint small repeating motif, a brownish-beige tight-loop
// carpet, mineral-fibre ceiling tiles on a 0.6 m grid, painted baseboards, and the opal diffuser
// of the troffers.
//
// Parent material: /Game/YellowRooms/M_YRSurface (TextureSampleParameter2D "BaseTex", vector
// "Tint", scalar "Roughness") and /Game/YellowRooms/M_YREmissive (vector "Emissive", scalar
// "Strength"), created by Content/Python/yr_setup.py. Without them it falls back to the engine's
// BasicShapeMaterial ("Color" only: flat colours, no texture) and logs a warning.
#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "YRMaterials.generated.h"

class UMaterialInterface;
class UMaterialInstanceDynamic;
class UTexture2D;

UENUM()
enum class EYRSurface : uint8
{
	Wallpaper,
	Carpet,
	Ceiling,
	Baseboard,
	Pillar,
	PassageWall,
	HoleDark,
	Count UMETA(Hidden)
};

UCLASS()
class YELLOWROOMS_API UYRMaterials : public UObject
{
	GENERATED_BODY()
public:
	void Init(uint32 Seed);
	UMaterialInterface* Get(EYRSurface S) const;
	/** One emissive instance per brightness bucket; troffers share them. */
	UMaterialInstanceDynamic* Troffer(float Brightness, float Warmth);
	/** Texture repeat size in metres (UVs are in metres / this). */
	static float RepeatMetres(EYRSurface S);
	bool HasTexturedParent() const { return bTextured; }

private:
	UTexture2D* MakeTexture(const TArray<FColor>& Pixels, int32 Size, bool bSRGB);
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> Surfaces;
	UPROPERTY() TArray<TObjectPtr<UTexture2D>> Textures;
	UPROPERTY() TMap<int32, TObjectPtr<UMaterialInstanceDynamic>> Troffers;
	UPROPERTY() TObjectPtr<UMaterialInterface> EmissiveParent;
	bool bTextured = false;
};
