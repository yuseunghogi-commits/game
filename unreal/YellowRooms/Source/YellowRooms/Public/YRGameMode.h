#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "YRGameMode.generated.h"

/** Spawns the world manager (which builds Level 0 procedurally) and starts the player at the opening view. */
UCLASS()
class YELLOWROOMS_API AYRGameMode : public AGameModeBase
{
	GENERATED_BODY()
public:
	AYRGameMode();
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
	virtual void StartPlay() override;
	virtual void RestartPlayer(AController* NewPlayer) override;
private:
	UPROPERTY() TObjectPtr<class AYRWorldManager> Manager;
	void EnsureManager();
	void SetupPostProcess();
};
