// First-person player: walk, run, crouch, look. Jump only where the level allows it
// (not in Level 0). In Level 0.5 the level moves the player and only asks this what is wished for (TakeWish). No body, hands or head bob: just a camera at eye height on a capsule.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Core/YRDriftWalk.h"
#include "YRCharacter.generated.h"

class UCameraComponent;
struct FInputActionValue;

UCLASS()
class YELLOWROOMS_API AYRCharacter : public ACharacter
{
	GENERATED_BODY()
public:
	AYRCharacter();
	virtual void BeginPlay() override;
	virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
	virtual void OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
	virtual void OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;

	bool IsRunning() const { return bRun; }
	/** What the player has asked for since the last call, where the level moves them itself (UYRWorldSubsystem::IsAfloat). */
	yr::drift::Wish TakeWish();

	UPROPERTY(VisibleAnywhere) TObjectPtr<UCameraComponent> Camera;

private:
	void Move(const FInputActionValue& V);
	void Look(const FInputActionValue& V);
	void RunOn(const FInputActionValue&) { bRun = true; UpdateSpeed(); }
	void RunOff(const FInputActionValue&) { bRun = false; UpdateSpeed(); }
	void ToggleCrouch(const FInputActionValue&);
	void TryJump(const FInputActionValue&);
	void JumpOff(const FInputActionValue&) { Asked.jump = false; }
	bool IsAfloat() const;
	void UpdateSpeed();
	/** Put the camera at the standing or crouched eye height from the settings. */
	void PlaceEye(bool bLow);

	bool bRun = false;
	yr::drift::Wish Asked;
};
