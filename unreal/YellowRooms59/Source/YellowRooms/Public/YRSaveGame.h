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
	/** From Level 3 on: what has been changed, as the level numbers it, in the order it was. */
	UPROPERTY() TArray<int32> Changed;
	/** Level 0.5: how one stands (feet, which way is down, heading, how far up one looks), and how far each picture has come together. */
	UPROPERTY() TArray<double> Stance;
	UPROPERTY() TArray<double> Pictures;
	/** Levels 8 to 12: what the stage keeps, in its own order. */
	UPROPERTY() TArray<double> Kept;
	/** By level, 0 to 12: in which way the player left it (Stage::Deed), -1 for one never left. The windows of Level 13 show it. */
	UPROPERTY() TArray<int32> Deeds;
	UPROPERTY() FVector PlayerLocation = FVector::ZeroVector;
	UPROPERTY() FRotator PlayerRotation = FRotator::ZeroRotator;
};
