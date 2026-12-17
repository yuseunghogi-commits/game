// First-person player for Level 0: walk, run, crouch, look; jump only where the level allows it
// (not in Level 0); E interacts with what is in front (light switches). No body or hands.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "YRCharacter.generated.h"

class UCameraComponent;
class AYRWorldManager;

UCLASS()
class YELLOWROOMS_API AYRCharacter : public ACharacter
{
	GENERATED_BODY()
public:
	AYRCharacter();
	virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
	virtual void Tick(float DeltaSeconds) override;

	/** What the crosshair is on, if it can be used (for the HUD prompt). */
	UPrimitiveComponent* FocusedInteractable() const { return Focus.Get(); }

	UPROPERTY(EditAnywhere, Category = "Yellow Rooms") float WalkSpeed = 140.f;
	UPROPERTY(EditAnywhere, Category = "Yellow Rooms") float RunSpeed = 320.f;
	UPROPERTY(EditAnywhere, Category = "Yellow Rooms") float CrouchSpeed = 80.f;
	UPROPERTY(EditAnywhere, Category = "Yellow Rooms") float ReachCm = 180.f;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UCameraComponent> Camera;

private:
	void MoveForward(float V);
	void MoveRight(float V);
	void Turn(float V) { AddControllerYawInput(V); }
	void LookUp(float V) { AddControllerPitchInput(V); }
	void RunOn() { bRun = true; }
	void RunOff() { bRun = false; }
	void CrouchToggle();
	void TryJump();
	void Interact();
	void SaveGame();
	void LoadGame();
	void ToggleDebug();
	AYRWorldManager* Manager() const;

	bool bRun = false;
	TWeakObjectPtr<UPrimitiveComponent> Focus;
};
