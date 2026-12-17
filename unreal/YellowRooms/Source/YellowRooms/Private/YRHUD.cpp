#include "YRHUD.h"

#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "YRCharacter.h"
#include "YRWorldManager.h"

void AYRHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas) return;
	const float Cx = Canvas->ClipX * 0.5f, Cy = Canvas->ClipY * 0.5f;
	DrawRect(FLinearColor(1.f, 1.f, 1.f, 0.35f), Cx - 1.5f, Cy - 1.5f, 3.f, 3.f);
	UFont* Font = GEngine ? GEngine->GetSmallFont() : nullptr;
	if (const AYRCharacter* C = Cast<AYRCharacter>(GetOwningPawn()))
		if (C->FocusedInteractable())
			DrawText(TEXT("E"), FLinearColor(1.f, 1.f, 0.9f, 0.8f), Cx + 10.f, Cy + 6.f, Font);
	if (GetWorld()->GetTimeSeconds() < 8.0)
		DrawText(TEXT("WASD move   Shift run   C crouch   E use   F5/F9 save/load   F3 debug"), FLinearColor(1.f, 1.f, 1.f, 0.6f), 24.f, Canvas->ClipY - 40.f, Font);
	for (TActorIterator<AYRWorldManager> It(GetWorld()); It; ++It)
		if (It->bShowDebug) DrawText(It->DebugText(), FLinearColor::White, 24.f, 24.f, Font);
}
