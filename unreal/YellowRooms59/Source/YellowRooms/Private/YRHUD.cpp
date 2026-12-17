#include "YRHUD.h"

#include "Engine/World.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "YRPlayerController.h"
#include "YRWorldSubsystem.h"

void AYRHUD::DrawHUD()
{
	Super::DrawHUD();
	const AYRPlayerController* PC = Cast<AYRPlayerController>(GetOwningPlayerController());
	if (!PC || !Canvas) return;
	UFont* Font = GEngine ? GEngine->GetSmallFont() : nullptr;
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < PC->MessageUntil && !PC->Message.IsEmpty())
	{
		const float A = static_cast<float>(FMath::Clamp(PC->MessageUntil - Now, 0.0, 1.0));
		DrawText(PC->Message, FLinearColor(0.9f, 0.9f, 0.85f, 0.8f * A), 24.f, Canvas->ClipY - 40.f, Font);
	}
	if (PC->IsDebugShown())
		if (const UYRWorldSubsystem* W = GetWorld()->GetSubsystem<UYRWorldSubsystem>())
			DrawText(W->DebugText(), FLinearColor(0.8f, 1.f, 0.8f, 0.9f), 24.f, 24.f, Font);
}
