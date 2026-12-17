#include "YRGameMode.h"

#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "YRCharacter.h"
#include "YRHUD.h"
#include "YRWorldManager.h"

AYRGameMode::AYRGameMode()
{
	DefaultPawnClass = AYRCharacter::StaticClass();
	HUDClass = AYRHUD::StaticClass();
}

void AYRGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
}

void AYRGameMode::EnsureManager()
{
	if (Manager) return;
	FActorSpawnParameters P;
	P.Name = TEXT("YRWorldManager");
	Manager = GetWorld()->SpawnActor<AYRWorldManager>(AYRWorldManager::StaticClass(), FTransform::Identity, P);
	SetupPostProcess();
}

void AYRGameMode::SetupPostProcess()
{
	// an ordinary old interior: fixed exposure (no eye-adaptation pumping), little bloom, no vignette
	APostProcessVolume* V = GetWorld()->SpawnActor<APostProcessVolume>();
	V->bUnbound = true;
	FPostProcessSettings& S = V->Settings;
	S.bOverride_AutoExposureMethod = true; S.AutoExposureMethod = AEM_Manual;
	S.bOverride_AutoExposureBias = true; S.AutoExposureBias = 9.5f;
	S.bOverride_BloomIntensity = true; S.BloomIntensity = 0.25f;
	S.bOverride_VignetteIntensity = true; S.VignetteIntensity = 0.f;
	S.bOverride_SceneFringeIntensity = true; S.SceneFringeIntensity = 0.f;
	S.bOverride_MotionBlurAmount = true; S.MotionBlurAmount = 0.f;
	S.bOverride_DynamicGlobalIlluminationMethod = true; S.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::Lumen;
	S.bOverride_ReflectionMethod = true; S.ReflectionMethod = EReflectionMethod::Lumen;
	S.bOverride_LumenSceneLightingQuality = true; S.LumenSceneLightingQuality = 1.f;
	S.bOverride_WhiteTemp = true; S.WhiteTemp = 5600.f; // keeps the troffers slightly warm on camera
}

void AYRGameMode::StartPlay()
{
	EnsureManager();
	Super::StartPlay();
}

AActor* AYRGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	EnsureManager();
	return Manager; // its transform is replaced in RestartPlayer
}

void AYRGameMode::RestartPlayer(AController* NewPlayer)
{
	EnsureManager();
	if (!NewPlayer) return;
	Manager->InitWorld(); // the start pose comes from the logical world
	// the floor and walls around the start exist, with collision, before the player does
	Manager->PrepareArea(Manager->StartLocation());
	const FTransform T(Manager->StartRotation(), Manager->StartLocation());
	RestartPlayerAtTransform(NewPlayer, T);
	NewPlayer->SetControlRotation(Manager->StartRotation());
}
