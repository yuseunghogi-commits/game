// One material per surface kind (yr::mesh::Surface) that the level uses, and its sounds, loaded from the assets that
// Content/Python/yr_setup.py creates. If an asset is missing (the setup script has not been run),
// a tinted engine material stands in and a warning is logged once: the game stays playable.
#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Mesh/YRRegionMesh.h"
#include "YRMaterialLibrary.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class USoundBase;

UCLASS()
class YELLOWROOMS_API UYRMaterialLibrary : public UObject
{
	GENERATED_BODY()
public:
	/** Load what this kind of level uses (game thread; once per level). */
	void Load(yr::Layout Layout);
	/** Null for a surface this level does not use, and for stains whose material is missing: those are left out. */
	UMaterialInterface* Get(yr::mesh::Surface S) const;
	/** What the creatures are covered with, and their sounds (Find); once per level that has any, after Load. The same in every level. */
	void LoadBodies();
	UMaterialInterface* Body(yr::mesh::Surface S) const;
	USoundBase* HumLoop() const { return Hum; }
	/** The sound of the place itself: Level 0's dead air, Level 1's large hall, Level 2's pipes, Level 3's house. */
	USoundBase* RoomLoop() const { return Room; }
	/** A drop of water; null in Level 0. */
	USoundBase* Drip() const { return Find(TEXT("S_YRDrip")); }
	USoundBase* Flicker() const { return FlickerSound; }
	/** Level 1's way out: a key of its pad, a wrong number, the door opening. */
	USoundBase* ExitKey() const { return ExitKeySound; }
	USoundBase* ExitDenied() const { return ExitDeniedSound; }
	USoundBase* ExitOpen() const { return ExitOpenSound; }
	/** Level 2: a knock somewhere along a pipe, a lamp turned in its holder, the lock's magnet, the iron door letting go. */
	USoundBase* Knock() const { return Find(TEXT("S_YRPipeKnock")); }
	USoundBase* TubeTurn() const { return TubeTurnSound; }
	USoundBase* MagnetLoop() const { return MagnetSound; }
	USoundBase* IronDoor() const { return IronDoorSound; }
	/** Any other sound of the level that is loaded, by its asset name. Of those recorded several times over it gives any but the one it gave last. */
	USoundBase* Find(const TCHAR* Name) const;
	/** The level's light comes with its meshes: the engine lights nothing in it. */
	bool IsOwnLight() const { return bOwnLight; }
	/** True when every surface material came from the project's own assets. */
	bool IsComplete() const { return bComplete; }

	/**
	 * Where a level has a sun (Level 4): the direction towards it (Unreal's axes), its light (lux, by colour) and what a
	 * window shows that it does not stand behind (cd/m2, by colour). The surfaces draw it themselves, without a shadow map.
	 */
	void SetSun(const FVector& Towards, const FLinearColor& Lux, const FLinearColor& Sky);

	/**
	 * Level 0.5 is drawn without a single light: what falls on a surface comes with its mesh, and the material puts the mist before it.
	 * EyeHigh: how high up in it the eye is; Clear: how far off it begins (m).
	 */
	void SetMist(double EyeHigh, double Clear);
	/** The mist itself, where nothing stands before it; loaded for Level 0.5 and for the corridor in Level 0 that leads there. Null when it is missing. */
	UMaterialInstanceDynamic* Mist() const { return MistMaterial; }

	/**
	 * Levels 8 to 12 are drawn without a light as well (M_YROwn): what falls on a surface comes with its mesh. The mist before
	 * it: its colour, how much a metre takes, how far off it begins (m); and everything's light, by this much. Out of doors
	 * the sky takes its place: its colour straight up (alpha 1; 0 for none), and how much brighter it is where the sun is.
	 */
	void SetAir(const FLinearColor& Mist, double PerM, double Clear, double Light, const FLinearColor& Over = FLinearColor(0, 0, 0, 0), const FLinearColor& Glare = FLinearColor::Black, const FVector& SunWay = FVector::UpVector);
	/** The same material once more, for something that moves and is lit where it is ("Here"); null where the surface has no such. */
	UMaterialInstanceDynamic* NewOwn(yr::mesh::Surface S);
	/** That one is no longer used. */
	void DropOwn(UMaterialInstanceDynamic* Old) { Own.Remove(Old); }

	/** Asset name of a surface's material instance, e.g. MI_YRWallpaper. */
	static FString MaterialName(yr::mesh::Surface S);

private:
	UPROPERTY() TArray<TObjectPtr<UMaterialInterface>> Surfaces;
	UPROPERTY() TMap<int32, TObjectPtr<UMaterialInterface>> Bodies; // by surface
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> Sunlit;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> Adrift;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> Own;
	UPROPERTY() TArray<TObjectPtr<UMaterialInterface>> OwnFrom; // by surface
	FLinearColor AirMist = FLinearColor::Black, AirOver = FLinearColor(0, 0, 0, 0), AirGlare = FLinearColor::Black;
	FVector AirSun = FVector::UpVector;
	double AirPer = 0, AirClear = 0, AirLight = 1;
	void Breathe(UMaterialInstanceDynamic* M) const;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> MistMaterial;
	UPROPERTY() TObjectPtr<USoundBase> Hum;
	UPROPERTY() TObjectPtr<USoundBase> Room;
	UPROPERTY() TObjectPtr<USoundBase> FlickerSound;
	UPROPERTY() TObjectPtr<USoundBase> ExitKeySound;
	UPROPERTY() TObjectPtr<USoundBase> ExitDeniedSound;
	UPROPERTY() TObjectPtr<USoundBase> ExitOpenSound;
	UPROPERTY() TObjectPtr<USoundBase> TubeTurnSound;
	UPROPERTY() TObjectPtr<USoundBase> MagnetSound;
	UPROPERTY() TObjectPtr<USoundBase> IronDoorSound;
	UPROPERTY() TMap<FString, TObjectPtr<USoundBase>> Named;
	mutable TMap<FString, int32> Last; // of those there are several of: which it was
	void Several();
	bool bComplete = false, bOwnLight = false;
};
