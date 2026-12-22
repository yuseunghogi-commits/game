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
	const UYRWorldSubsystem* W = GetWorld()->GetSubsystem<UYRWorldSubsystem>();
	if (!W) return;
	if (const int32 Key = W->AimedKey(); Key != yr::exitpad::kNone)
	{
		const float X = Canvas->ClipX * 0.5f, Y = Canvas->ClipY * 0.5f;
		DrawRect(FLinearColor(0.9f, 0.9f, 0.85f, 0.8f), X - 2.f, Y - 2.f, 4.f, 4.f);
		const FString Keys = FString::Printf(TEXT("Left click / E: press %s     Right click / Q: clear"), UTF8_TO_TCHAR(yr::KeyText(Key).c_str()));
		float Wide = 0.f, High = 0.f;
		GetTextSize(Keys, Wide, High, Font);
		DrawText(Keys, FLinearColor(0.9f, 0.9f, 0.85f, 0.6f), X - Wide * 0.5f, Canvas->ClipY - 70.f, Font);
	}
	if (PC->IsDebugShown()) DrawText(W->DebugText(), FLinearColor(0.8f, 1.f, 0.8f, 0.9f), 24.f, 24.f, Font);
}
