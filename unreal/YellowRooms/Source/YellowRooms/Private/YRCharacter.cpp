#include "YRCharacter.h"

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "YRWorldManager.h"

AYRCharacter::AYRCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	GetCapsuleComponent()->InitCapsuleSize(25.f, 88.f);
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(GetCapsuleComponent());
	Camera->SetRelativeLocation(FVector(0.f, 0.f, 72.f)); // eye at about 1.6 m
	Camera->bUsePawnControlRotation = true;
	Camera->SetFieldOfView(90.f);
	bUseControllerRotationYaw = true;
	UCharacterMovementComponent* M = GetCharacterMovement();
	M->MaxWalkSpeed = WalkSpeed;
	M->MaxWalkSpeedCrouched = CrouchSpeed;
	M->NavAgentProps.bCanCrouch = true;
	M->BrakingDecelerationWalking = 1400.f;
	M->MaxStepHeight = 45.f;
	M->SetCrouchedHalfHeight(55.f);
	JumpMaxCount = 0; // per level: Level 0 has no jumping
}

void AYRCharacter::SetupPlayerInputComponent(UInputComponent* Input)
{
	Super::SetupPlayerInputComponent(Input);
	Input->BindAxis("MoveForward", this, &AYRCharacter::MoveForward);
	Input->BindAxis("MoveRight", this, &AYRCharacter::MoveRight);
	Input->BindAxis("Turn", this, &AYRCharacter::Turn);
	Input->BindAxis("LookUp", this, &AYRCharacter::LookUp);
	Input->BindAction("Run", IE_Pressed, this, &AYRCharacter::RunOn);
	Input->BindAction("Run", IE_Released, this, &AYRCharacter::RunOff);
	Input->BindAction("Crouch", IE_Pressed, this, &AYRCharacter::CrouchToggle);
	Input->BindAction("Jump", IE_Pressed, this, &AYRCharacter::TryJump);
	Input->BindAction("Interact", IE_Pressed, this, &AYRCharacter::Interact);
	Input->BindAction("QuickSave", IE_Pressed, this, &AYRCharacter::SaveGame);
	Input->BindAction("QuickLoad", IE_Pressed, this, &AYRCharacter::LoadGame);
	Input->BindAction("ToggleDebug", IE_Pressed, this, &AYRCharacter::ToggleDebug);
}

AYRWorldManager* AYRCharacter::Manager() const
{
	for (TActorIterator<AYRWorldManager> It(GetWorld()); It; ++It) return *It;
	return nullptr;
}

void AYRCharacter::MoveForward(float V) { if (V != 0.f) AddMovementInput(FRotationMatrix(FRotator(0, GetControlRotation().Yaw, 0)).GetUnitAxis(EAxis::X), V); }
void AYRCharacter::MoveRight(float V) { if (V != 0.f) AddMovementInput(FRotationMatrix(FRotator(0, GetControlRotation().Yaw, 0)).GetUnitAxis(EAxis::Y), V); }

void AYRCharacter::CrouchToggle()
{
	// contextual: under a low obstruction the movement component keeps the player crouched
	if (bIsCrouched) UnCrouch(); else Crouch();
}

void AYRCharacter::TryJump()
{
	const AYRWorldManager* M = Manager();
	if (M && M->IsJumpAllowed()) { JumpMaxCount = 1; Jump(); }
}

void AYRCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	GetCharacterMovement()->MaxWalkSpeed = bRun && !bIsCrouched ? RunSpeed : WalkSpeed;
	// what is under the crosshair
	Focus.Reset();
	const FVector From = Camera->GetComponentLocation();
	const FVector To = From + Camera->GetForwardVector() * ReachCm;
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(YRInteract), false, this);
	if (GetWorld()->LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, Q) && Hit.GetComponent() && Hit.GetComponent()->ComponentHasTag(TEXT("YRSwitch")))
		Focus = Hit.GetComponent();
}

void AYRCharacter::Interact()
{
	if (AYRWorldManager* M = Manager()) if (Focus.IsValid()) M->ToggleSwitch(Focus.Get());
}

void AYRCharacter::SaveGame() { if (AYRWorldManager* M = Manager()) M->SaveToSlot(TEXT("YellowRooms")); }
void AYRCharacter::LoadGame() { if (AYRWorldManager* M = Manager()) M->LoadFromSlot(TEXT("YellowRooms")); }
void AYRCharacter::ToggleDebug() { if (AYRWorldManager* M = Manager()) M->bShowDebug = !M->bShowDebug; }
