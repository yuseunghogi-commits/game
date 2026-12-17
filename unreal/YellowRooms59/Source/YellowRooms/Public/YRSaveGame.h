#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "YRSaveGame.generated.h"

/** The logical world (regions, topology, persistence) and the player's pose. Geometry is rebuilt from it. */
UCLASS()
class YELLOWROOMS_API UYRSaveGame : public USaveGame
{
	GENERATED_BODY()
public:
	UPROPERTY() FString Level = TEXT("level0");
	UPROPERTY() int64 Seed = 0;
	UPROPERTY() FString WorldBlob;
	UPROPERTY() FVector PlayerLocation = FVector::ZeroVector;
	UPROPERTY() FRotator PlayerRotation = FRotator::ZeroRotator;
};
