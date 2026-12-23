// Player controller: creates the Enhanced Input actions and mapping context in code (no input
// assets needed), and handles the session keys: release the mouse, debug overlay, quick save/load.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "YRPlayerController.generated.h"

class UInputAction;
class UInputMappingContext;
struct FInputActionValue;

USTRUCT()
struct FYRInputActions
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<UInputAction> Move;    // Axis2D: x = right, y = forward
	UPROPERTY() TObjectPtr<UInputAction> Look;    // Axis2D: x = yaw, y = pitch
	UPROPERTY() TObjectPtr<UInputAction> Run;
	UPROPERTY() TObjectPtr<UInputAction> Crouch;
	UPROPERTY() TObjectPtr<UInputAction> Jump;
	UPROPERTY() TObjectPtr<UInputAction> Use;     // what is looked at from close by: a key of the keypad, a lamp
	UPROPERTY() TObjectPtr<UInputAction> Clear; // what was typed on the keypad
	UPROPERTY() TObjectPtr<UInputAction> ReleaseMouse;
	UPROPERTY() TObjectPtr<UInputAction> ToggleDebug;
	UPROPERTY() TObjectPtr<UInputAction> QuickSave;
	UPROPERTY() TObjectPtr<UInputAction> QuickLoad;
	UPROPERTY() TObjectPtr<UInputMappingContext> Context;
};

UCLASS()
class YELLOWROOMS_API AYRPlayerController : public APlayerController
{
	GENERATED_BODY()
public:
	/** The actions, created on first use (the pawn binds them when possessed). */
	const FYRInputActions& Actions();
	bool IsDebugShown() const { return bDebug; }
	/** Where the level moves the player it turns the view too, any way up: the engine would keep the head upright. */
	virtual void UpdateRotation(float DeltaTime) override;
	/** A short line at the bottom of the screen. */
	void Say(const FString& Text, double Seconds = 2.5);
	double MessageUntil = 0;
	FString Message;

protected:
	virtual void BeginPlay() override;
	virtual void SetupInputComponent() override;

private:
	void CreateActions();
	void ReleaseMouse(const FInputActionValue&);
	void ToggleDebug(const FInputActionValue&) { bDebug = !bDebug; }
	void QuickSave(const FInputActionValue&);
	void QuickLoad(const FInputActionValue&);
	void Use(const FInputActionValue&) { UseAimed(false); }
	void Clear(const FInputActionValue&) { UseAimed(true); }
	void UseAimed(bool bClear);

	UPROPERTY() FYRInputActions A;
	bool bDebug = false;
	bool bMouseFree = false;
};
