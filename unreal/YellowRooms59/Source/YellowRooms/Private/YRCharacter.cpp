#include "YRCharacter.h"

#include "Engine/World.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "EnhancedInputComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputActionValue.h"
#include "YRPlayerController.h"
#include "YRSettings.h"
#include "YRWorldSubsystem.h"
#include "Mesh/YRRegionMesh.h"

AYRCharacter::AYRCharacter()
{
	PrimaryActorTick.bCanEverTick = false;
	// 1.80 m capsule; the ceiling is 2.75 m, the arches spring at 2.0 m or more
	GetCapsuleComponent()->InitCapsuleSize(32.f, 90.f);
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(GetCapsuleComponent());
	Camera->SetRelativeLocation(FVector(0.f, 0.f, 55.f)); // PlaceEye sets it from the settings
	Camera->bUsePawnControlRotation = true;
	Camera->SetFieldOfView(90.f);
	bUseControllerRotationYaw = true;
	bUseControllerRotationPitch = false;
	BaseEyeHeight = 55.f;
	CrouchedEyeHeight = 40.f;

	UCharacterMovementComponent* M = GetCharacterMovement();
	M->GetNavAgentPropertiesRef().bCanCrouch = true;
	M->SetCrouchedHalfHeight(55.f);
	M->MaxStepHeight = static_cast<float>(yr::mesh::kStepUp * 100.0); // a hole's lid lies within one step (YRRegionMesh.h)
	M->BrakingDecelerationWalking = 1400.f;
	M->GroundFriction = 9.f;
	M->MaxAcceleration = 1200.f;
	M->JumpZVelocity = 300.f;
	M->bCanWalkOffLedgesWhenCrouching = true;
}

void AYRCharacter::BeginPlay()
{
	Super::BeginPlay();
	PlaceEye(false);
	UpdateSpeed();
}

void AYRCharacter::SetupPlayerInputComponent(UInputComponent* Input)
{
	Super::SetupPlayerInputComponent(Input);
	UEnhancedInputComponent* E = Cast<UEnhancedInputComponent>(Input);
	AYRPlayerController* PC = Cast<AYRPlayerController>(GetController());
	if (!E || !PC) return;
	const FYRInputActions& A = PC->Actions();
	E->BindAction(A.Move, ETriggerEvent::Triggered, this, &AYRCharacter::Move);
	E->BindAction(A.Look, ETriggerEvent::Triggered, this, &AYRCharacter::Look);
	E->BindAction(A.Run, ETriggerEvent::Started, this, &AYRCharacter::RunOn);
	E->BindAction(A.Run, ETriggerEvent::Completed, this, &AYRCharacter::RunOff);
	E->BindAction(A.Crouch, ETriggerEvent::Started, this, &AYRCharacter::ToggleCrouch);
	E->BindAction(A.Jump, ETriggerEvent::Started, this, &AYRCharacter::TryJump);
	E->BindAction(A.Jump, ETriggerEvent::Completed, this, &AYRCharacter::JumpOff);
}

bool AYRCharacter::IsAfloat() const
{
	const UYRWorldSubsystem* W = GetWorld() ? GetWorld()->GetSubsystem<UYRWorldSubsystem>() : nullptr;
	return W && W->IsAfloat();
}

yr::drift::Wish AYRCharacter::TakeWish()
{
	yr::drift::Wish Now = Asked;
	Now.run = bRun;
	Asked.ahead = Asked.side = Asked.turn = Asked.lift = 0; // asked for again each frame; the rest is held
	return Now;
}

void AYRCharacter::Move(const FInputActionValue& V)
{
	const FVector2D In = V.Get<FVector2D>();
	if (IsAfloat()) { Asked.ahead = In.Y; Asked.side = In.X; return; }
	if (!Controller) return;
	const FRotator Yaw(0.f, Controller->GetControlRotation().Yaw, 0.f);
	AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::X), In.Y);
	AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y), In.X);
}

void AYRCharacter::Look(const FInputActionValue& V)
{
	const FVector2D In = V.Get<FVector2D>();
	if (IsAfloat())
	{
		// as far, and the same way, as the controller would turn for it (its input scales are 2.5 and -2.5 degrees)
		Asked.turn += FMath::DegreesToRadians(In.X * 2.5);
		Asked.lift -= FMath::DegreesToRadians(In.Y * 2.5);
		return;
	}
	AddControllerYawInput(In.X);
	AddControllerPitchInput(In.Y);
}

void AYRCharacter::ToggleCrouch(const FInputActionValue&)
{
	if (IsAfloat()) { Asked.careful = !Asked.careful; return; }
	Asked.careful = false;
	if (bIsCrouched) UnCrouch(); else Crouch();
}

void AYRCharacter::TryJump(const FInputActionValue&)
{
	const UYRWorldSubsystem* W = GetWorld() ? GetWorld()->GetSubsystem<UYRWorldSubsystem>() : nullptr;
	if (W && W->IsAfloat()) Asked.jump = true;
	else if (W && W->IsJumpAllowed()) Jump();
}

void AYRCharacter::OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnStartCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	PlaceEye(true);
	UpdateSpeed();
}

void AYRCharacter::OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnEndCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	PlaceEye(false);
	UpdateSpeed();
}

void AYRCharacter::PlaceEye(bool bLow)
{
	// The camera hangs off the capsule's centre: 90 cm above the floor when standing, 55 when crouched.
	// Set after the engine's own handling, which goes back to the class default when standing up.
	const UYRSettings& S = UYRSettings::Get();
	BaseEyeHeight = bLow ? S.CrouchEyeHeightCm - 55.f : S.EyeHeightCm - 90.f;
	Camera->SetRelativeLocation(FVector(0.f, 0.f, BaseEyeHeight));
}

void AYRCharacter::UpdateSpeed()
{
	const UYRSettings& S = UYRSettings::Get();
	UCharacterMovementComponent* M = GetCharacterMovement();
	M->MaxWalkSpeed = bRun ? S.RunSpeed : S.WalkSpeed;
	M->MaxWalkSpeedCrouched = S.CrouchSpeed;
}
