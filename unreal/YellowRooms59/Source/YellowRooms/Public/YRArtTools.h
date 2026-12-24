// Draws the game's surfaces in full (Art/YRRelief.h): 2K or 4K pictures of colour, relief and shine. They are far too
// large to be handed about with the project, so Content/Python/yr_setup.py has them drawn here, on the computer the
// project is set up on, and imports them.
#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "YRArtTools.generated.h"

UCLASS()
class YELLOWROOMS_API UYRArtTools : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
public:
	/**
	 * Writes T_YR<surface>.png, _N.png and _S.png of every surface into Folder, up to Most texels wide, on several cores.
	 * What is there already in that size is kept. Returns how many surfaces are there now. Only in the editor: elsewhere 0.
	 */
	UFUNCTION(BlueprintCallable, Category = "Yellow Rooms")
	static int32 WriteSurfaceMaps(const FString& Folder, int32 Most);
};
