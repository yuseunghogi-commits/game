// Minimal overlay: the control hint at the start and short messages; a dot and the keys while the
// player looks at a part of Level 1's lock from close by; F3 shows world statistics.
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
