#include "YRPlayerController.h"

#include "Engine/World.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "YRSettings.h"
#include "YRWorldSubsystem.h"

namespace
{
	UInputAction* NewAction(UObject* Outer, const TCHAR* Name, EInputActionValueType Type)
	{
		UInputAction* Act = NewObject<UInputAction>(Outer, Name);
		Act->ValueType = Type;
		return Act;
	}
	const TCHAR* kSlot = TEXT("YRQuick");
}

const FYRInputActions& AYRPlayerController::Actions()
{
	if (!A.Context) CreateActions();
	return A;
}

void AYRPlayerController::CreateActions()
{
	A.Move = NewAction(this, TEXT("IA_Move"), EInputActionValueType::Axis2D);
	A.Look = NewAction(this, TEXT("IA_Look"), EInputActionValueType::Axis2D);
	A.Run = NewAction(this, TEXT("IA_Run"), EInputActionValueType::Boolean);
	A.Crouch = NewAction(this, TEXT("IA_Crouch"), EInputActionValueType::Boolean);
	A.Jump = NewAction(this, TEXT("IA_Jump"), EInputActionValueType::Boolean);
	A.Use = NewAction(this, TEXT("IA_Use"), EInputActionValueType::Boolean);
	A.Clear = NewAction(this, TEXT("IA_Clear"), EInputActionValueType::Boolean);
	A.ReleaseMouse = NewAction(this, TEXT("IA_ReleaseMouse"), EInputActionValueType::Boolean);
	A.ToggleDebug = NewAction(this, TEXT("IA_ToggleDebug"), EInputActionValueType::Boolean);
	A.QuickSave = NewAction(this, TEXT("IA_QuickSave"), EInputActionValueType::Boolean);
	A.QuickLoad = NewAction(this, TEXT("IA_QuickLoad"), EInputActionValueType::Boolean);
	UInputMappingContext* C = NewObject<UInputMappingContext>(this, TEXT("IMC_YRDefault"));
	A.Context = C;

	// WASD: a 1D key into a 2D action; W/S drive y (swizzled), A/S negative
	auto Swizzle = [&]() { UInputModifierSwizzleAxis* M = NewObject<UInputModifierSwizzleAxis>(C); M->Order = EInputAxisSwizzle::YXZ; return M; };
	auto Negate = [&]() { return NewObject<UInputModifierNegate>(C); };
	C->MapKey(A.Move, EKeys::D);
	C->MapKey(A.Move, EKeys::A).Modifiers.Add(Negate());
	C->MapKey(A.Move, EKeys::W).Modifiers.Add(Swizzle());
	{
		FEnhancedActionKeyMapping& M = C->MapKey(A.Move, EKeys::S);
		M.Modifiers.Add(Swizzle());
		M.Modifiers.Add(Negate());
	}
	C->MapKey(A.Move, EKeys::Gamepad_Left2D);
	{
		// mouse: up looks up (negate y); scaled to the configured sensitivity
		FEnhancedActionKeyMapping& M = C->MapKey(A.Look, EKeys::Mouse2D);
		UInputModifierNegate* N = NewObject<UInputModifierNegate>(C);
		N->bX = false; N->bY = true; N->bZ = false;
		M.Modifiers.Add(N);
		UInputModifierScalar* S = NewObject<UInputModifierScalar>(C);
		S->Scalar = FVector(UYRSettings::Get().MouseSensitivity);
		M.Modifiers.Add(S);
	}
	{
		// right stick: a rate, not a delta. Dead zone, up looks up, scaled by frame time so the turn
		// speed (about 150 deg/s at full tilt with the legacy x2.5 input scale) does not depend on fps
		FEnhancedActionKeyMapping& M = C->MapKey(A.Look, EKeys::Gamepad_Right2D);
		UInputModifierDeadZone* D = NewObject<UInputModifierDeadZone>(C);
		D->LowerThreshold = 0.18f;
		M.Modifiers.Add(D);
		UInputModifierNegate* N = NewObject<UInputModifierNegate>(C);
		N->bX = false; N->bY = true; N->bZ = false;
		M.Modifiers.Add(N);
		UInputModifierScalar* S = NewObject<UInputModifierScalar>(C);
		S->Scalar = FVector(60.0);
		M.Modifiers.Add(S);
		M.Modifiers.Add(NewObject<UInputModifierScaleByDeltaTime>(C));
	}
	C->MapKey(A.Run, EKeys::LeftShift);
	C->MapKey(A.Run, EKeys::Gamepad_LeftThumbstick);
	C->MapKey(A.Crouch, EKeys::C);
	C->MapKey(A.Crouch, EKeys::LeftControl);
	C->MapKey(A.Crouch, EKeys::Gamepad_FaceButton_Right);
	C->MapKey(A.Jump, EKeys::SpaceBar);
	C->MapKey(A.Jump, EKeys::Gamepad_RightShoulder);
	C->MapKey(A.Use, EKeys::LeftMouseButton);
	C->MapKey(A.Use, EKeys::E);
	C->MapKey(A.Use, EKeys::Gamepad_FaceButton_Bottom);
	C->MapKey(A.Clear, EKeys::RightMouseButton);
	C->MapKey(A.Clear, EKeys::Q);
	C->MapKey(A.Clear, EKeys::Gamepad_FaceButton_Left);
	C->MapKey(A.ReleaseMouse, EKeys::Escape);
	C->MapKey(A.ReleaseMouse, EKeys::Tab); // in the editor, Esc ends Play In Editor
	C->MapKey(A.ToggleDebug, EKeys::F3);
	C->MapKey(A.QuickSave, EKeys::F5);
	C->MapKey(A.QuickLoad, EKeys::F9);
}

void AYRPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (ULocalPlayer* LP = GetLocalPlayer())
		if (UEnhancedInputLocalPlayerSubsystem* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LP))
			Sub->AddMappingContext(Actions().Context, 0);
	SetInputMode(FInputModeGameOnly());
	SetShowMouseCursor(false);
	Say(TEXT("WASD move   Mouse look   Shift run   C crouch   Esc/Tab release mouse   F5/F9 save/load   F3 info"), 8.0);
}

void AYRPlayerController::UpdateRotation(float DeltaTime)
{
	const UYRWorldSubsystem* W = GetWorld()->GetSubsystem<UYRWorldSubsystem>();
	if (!W || !W->IsAfloat()) Super::UpdateRotation(DeltaTime);
}

void AYRPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	if (UEnhancedInputComponent* E = Cast<UEnhancedInputComponent>(InputComponent))
	{
		const FYRInputActions& Act = Actions();
		E->BindAction(Act.Use, ETriggerEvent::Started, this, &AYRPlayerController::Use);
		E->BindAction(Act.Clear, ETriggerEvent::Started, this, &AYRPlayerController::Clear);
		E->BindAction(Act.ReleaseMouse, ETriggerEvent::Started, this, &AYRPlayerController::ReleaseMouse);
		E->BindAction(Act.ToggleDebug, ETriggerEvent::Started, this, &AYRPlayerController::ToggleDebug);
		E->BindAction(Act.QuickSave, ETriggerEvent::Started, this, &AYRPlayerController::QuickSave);
		E->BindAction(Act.QuickLoad, ETriggerEvent::Started, this, &AYRPlayerController::QuickLoad);
	}
}

void AYRPlayerController::ReleaseMouse(const FInputActionValue&)
{
	bMouseFree = !bMouseFree;
	SetShowMouseCursor(bMouseFree);
	if (bMouseFree) { FInputModeGameAndUI M; M.SetHideCursorDuringCapture(false); SetInputMode(M); }
	else SetInputMode(FInputModeGameOnly());
}

void AYRPlayerController::QuickSave(const FInputActionValue&)
{
	UYRWorldSubsystem* W = GetWorld()->GetSubsystem<UYRWorldSubsystem>();
	Say(W && W->SaveToSlot(kSlot) ? TEXT("Saved") : TEXT("Save failed"));
}

void AYRPlayerController::QuickLoad(const FInputActionValue&)
{
	UYRWorldSubsystem* W = GetWorld()->GetSubsystem<UYRWorldSubsystem>();
	Say(W && W->LoadFromSlot(kSlot) ? TEXT("Loaded") : TEXT("Nothing to load"));
}

void AYRPlayerController::UseAimed(bool bClear)
{
	if (bMouseFree) return; // the click belongs to the pointer
	if (UYRWorldSubsystem* W = GetWorld()->GetSubsystem<UYRWorldSubsystem>()) W->Use(bClear);
}

void AYRPlayerController::Say(const FString& Text, double Seconds)
{
	Message = Text;
	MessageUntil = GetWorld()->GetTimeSeconds() + Seconds;
}
