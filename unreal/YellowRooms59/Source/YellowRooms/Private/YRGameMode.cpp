#include "YRGameMode.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "YRCharacter.h"
#include "YRHUD.h"
#include "YRPlayerController.h"
#include "YRWorldSubsystem.h"

AYRGameMode::AYRGameMode()
{
	DefaultPawnClass = AYRCharacter::StaticClass();
	PlayerControllerClass = AYRPlayerController::StaticClass();
	HUDClass = AYRHUD::StaticClass();
}

void AYRGameMode::StartPlay()
{
	if (UYRWorldSubsystem* W = GetWorld()->GetSubsystem<UYRWorldSubsystem>()) W->Begin();
	Super::StartPlay();
}

AActor* AYRGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	// no PlayerStart in the Entry map: RestartPlayer places the player itself
	return nullptr;
}

void AYRGameMode::RestartPlayer(AController* NewPlayer)
{
	UYRWorldSubsystem* W = GetWorld()->GetSubsystem<UYRWorldSubsystem>();
	if (!NewPlayer || !W) { Super::RestartPlayer(NewPlayer); return; }
	W->Begin();
	// the floor and walls around the start exist, with collision, before the player does
	W->PrepareArea(W->StartLocation());
	const FTransform T(W->StartRotation(), W->StartLocation());
	RestartPlayerAtTransform(NewPlayer, T);
	NewPlayer->SetControlRotation(W->StartRotation());
}
