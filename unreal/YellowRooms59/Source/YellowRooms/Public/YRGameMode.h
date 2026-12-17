// Game mode of the procedural Level 0: starts the world subsystem and spawns the player where the
// logical world says, after the area around that point has been built (collision included).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "YRGameMode.generated.h"

UCLASS()
class YELLOWROOMS_API AYRGameMode : public AGameModeBase
{
	GENERATED_BODY()
public:
	AYRGameMode();
	virtual void StartPlay() override;
	virtual void RestartPlayer(AController* NewPlayer) override;
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
};
