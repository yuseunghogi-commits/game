#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "YRSaveGame.generated.h"

/** The logical world and the player's pose. Geometry is rebuilt from it. */
UCLASS()
class YELLOWROOMS_API UYRSaveGame : public USaveGame
{
	GENERATED_BODY()
public:
	UPROPERTY() FString Level = TEXT("level0");
	UPROPERTY() int64 Seed = 0;
	UPROPERTY() FString WorldBlob;
	/** Levels laid out once and for all (Level 2 on): which layout this was, and what the player has changed in it. */
	UPROPERTY() int64 MapPrint = 0;
	UPROPERTY() TArray<int32> LampsOut;
	UPROPERTY() FVector PlayerLocation = FVector::ZeroVector;
	UPROPERTY() FRotator PlayerRotation = FRotator::ZeroRotator;
};
