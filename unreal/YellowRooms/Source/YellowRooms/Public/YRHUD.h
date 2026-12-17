// Minimal HUD: a small centre dot, an "E" prompt when a switch is in reach, a short controls line
// for the first seconds, and (F3) a debug line with the director state and frame timings.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "YRHUD.generated.h"

UCLASS()
class YELLOWROOMS_API AYRHUD : public AHUD
{
	GENERATED_BODY()
public:
	virtual void DrawHUD() override;
};
