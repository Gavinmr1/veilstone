// Copyright Epic Games, Inc. All Rights Reserved.

#include "VeilstoneCharacter.h"
#include "VeilstoneStaffPresentation.h"
#include "VeilstoneViewMesh.h"
#include "Animation/AnimInstance.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "InputActionValue.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Portal/VeilstonePortalCasterComponent.h"
#include "Portal/VeilstonePortalPreview.h"
#include "Veilstone.h"

AVeilstoneCharacter::AVeilstoneCharacter()
{
	// Set size for collision capsule
	GetCapsuleComponent()->InitCapsuleSize(55.f, 96.0f);
	
	// Create the first person mesh that will be viewed only by this character's owner
	FirstPersonMesh = CreateDefaultSubobject<UVeilstoneViewMesh>(TEXT("First Person Mesh"));

	FirstPersonMesh->SetupAttachment(GetMesh());
	FirstPersonMesh->SetOnlyOwnerSee(true);
	FirstPersonMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
	FirstPersonMesh->SetCollisionProfileName(FName("NoCollision"));

	// Create the Camera Component	
	FirstPersonCameraComponent = CreateDefaultSubobject<UCameraComponent>(TEXT("First Person Camera"));
	FirstPersonCameraComponent->SetupAttachment(FirstPersonMesh, FName("head"));
	FirstPersonCameraComponent->SetRelativeLocationAndRotation(FVector(-2.8f, 5.89f, 0.0f), FRotator(0.0f, 90.0f, -90.0f));
	FirstPersonCameraComponent->bUsePawnControlRotation = true;
	FirstPersonCameraComponent->bEnableFirstPersonFieldOfView = true;
	FirstPersonCameraComponent->bEnableFirstPersonScale = true;
	FirstPersonCameraComponent->FirstPersonFieldOfView = 70.0f;
	FirstPersonCameraComponent->FirstPersonScale = 0.6f;

	PortalCasterComponent = CreateDefaultSubobject<UVeilstonePortalCasterComponent>(TEXT("PortalCasterComponent"));
	StaffPresentation = CreateDefaultSubobject<UVeilstoneStaffPresentation>(TEXT("StaffPresentation"));

	// configure the character comps
	GetMesh()->SetOwnerNoSee(true);
	GetMesh()->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::WorldSpaceRepresentation;

	GetCapsuleComponent()->SetCapsuleSize(34.0f, 96.0f);

	// Configure character movement
	GetCharacterMovement()->BrakingDecelerationFalling = 0.0f;
	GetCharacterMovement()->AirControl = 0.5f;

	UnlockedElements.Add(EVeilstoneElement::Ice);
}

void AVeilstoneCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{	
	// Set up action bindings
	if (UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		// Jumping
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Started, this, &AVeilstoneCharacter::DoJumpStart);
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Completed, this, &AVeilstoneCharacter::DoJumpEnd);

		// Moving
		EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AVeilstoneCharacter::MoveInput);

		// Looking/Aiming
		EnhancedInputComponent->BindAction(LookAction, ETriggerEvent::Triggered, this, &AVeilstoneCharacter::LookInput);
		EnhancedInputComponent->BindAction(MouseLookAction, ETriggerEvent::Triggered, this, &AVeilstoneCharacter::LookInput);

		// Portal targeting
		if (CastPortalAction)
		{
			EnhancedInputComponent->BindAction(CastPortalAction, ETriggerEvent::Started, this, &AVeilstoneCharacter::CastPortal);
		}

		if (SelectIceAction)
		{
			EnhancedInputComponent->BindAction(SelectIceAction, ETriggerEvent::Started, this, &AVeilstoneCharacter::SelectIce);
		}

		if (SelectWindAction)
		{
			EnhancedInputComponent->BindAction(SelectWindAction, ETriggerEvent::Started, this, &AVeilstoneCharacter::SelectWind);
		}

		if (SelectFireAction)
		{
			EnhancedInputComponent->BindAction(SelectFireAction, ETriggerEvent::Started, this, &AVeilstoneCharacter::SelectFire);
		}

		if (SelectMagmaAction)
		{
			EnhancedInputComponent->BindAction(SelectMagmaAction, ETriggerEvent::Started, this, &AVeilstoneCharacter::SelectMagma);
		}

		if (SelectWaterAction)
		{
			EnhancedInputComponent->BindAction(SelectWaterAction, ETriggerEvent::Started, this, &AVeilstoneCharacter::SelectWater);
		}
	}
	else
	{
		UE_LOG(LogVeilstone, Error, TEXT("'%s' Failed to find an Enhanced Input Component! This template is built to use the Enhanced Input system. If you intend to use the legacy system, then you will need to update this C++ file."), *GetNameSafe(this));
	}
}


void AVeilstoneCharacter::MoveInput(const FInputActionValue& Value)
{
	// get the Vector2D move axis
	FVector2D MovementVector = Value.Get<FVector2D>();

	// pass the axis values to the move input
	DoMove(MovementVector.X, MovementVector.Y);

}

void AVeilstoneCharacter::LookInput(const FInputActionValue& Value)
{
	// get the Vector2D look axis
	FVector2D LookAxisVector = Value.Get<FVector2D>();

	// pass the axis values to the aim input
	DoAim(LookAxisVector.X, LookAxisVector.Y);

}

void AVeilstoneCharacter::CastPortal()
{
	if (!PortalCasterComponent)
	{
		return;
	}

	FVeilstonePortalTarget Target;
	if (!PortalCasterComponent->FindPortalTarget(Target) || !Target.bIsValid)
	{
		StaffPresentation->Cue(EStaffCue::Rejected);
		return;
	}

	AVeilstonePortalPreview* Preview = PortalCasterComponent->SpawnPortalPreview(Target, SelectedElement);
	const bool bSpawned = Preview && Preview->SpawnSelectedElement();
	StaffPresentation->Cue(bSpawned ? EStaffCue::Cast : EStaffCue::Rejected);

	UE_LOG(
		LogVeilstone,
		Log,
		TEXT("Portal target: Location=%s Normal=%s Actor=%s"),
		*Target.Location.ToCompactString(),
		*Target.SurfaceNormal.ToCompactString(),
		*GetNameSafe(Target.HitActor.Get()));
}

void AVeilstoneCharacter::SelectElement(const EVeilstoneElement NewElement)
{
	if (!IsElementUnlocked(NewElement) || SelectedElement == NewElement)
	{
		return;
	}

	SelectedElement = NewElement;
	OnSelectedElementChanged(SelectedElement);
	StaffPresentation->Cue(EStaffCue::Switch);
}

bool AVeilstoneCharacter::IsElementUnlocked(const EVeilstoneElement Element) const
{
	return UnlockedElements.Contains(Element);
}

bool AVeilstoneCharacter::UnlockElement(const EVeilstoneElement Element)
{
	if (UnlockedElements.Contains(Element))
	{
		return false;
	}

	UnlockedElements.Add(Element);
	OnElementUnlocked(Element);
	StaffPresentation->Cue(EStaffCue::Collect);
	return true;
}

void AVeilstoneCharacter::SelectIce()
{
	SelectElement(EVeilstoneElement::Ice);
}

void AVeilstoneCharacter::SelectWind()
{
	SelectElement(EVeilstoneElement::Wind);
}

void AVeilstoneCharacter::SelectFire()
{
	SelectElement(EVeilstoneElement::Fire);
}

void AVeilstoneCharacter::SelectMagma()
{
	SelectElement(EVeilstoneElement::Magma);
}

void AVeilstoneCharacter::SelectWater()
{
	SelectElement(EVeilstoneElement::Water);
}

void AVeilstoneCharacter::DoAim(float Yaw, float Pitch)
{
	if (GetController())
	{
		// pass the rotation inputs
		AddControllerYawInput(Yaw);
		AddControllerPitchInput(Pitch);
	}
}

void AVeilstoneCharacter::DoMove(float Right, float Forward)
{
	if (GetController())
	{
		// pass the move inputs
		AddMovementInput(GetActorRightVector(), Right);
		AddMovementInput(GetActorForwardVector(), Forward);
	}
}

void AVeilstoneCharacter::DoJumpStart()
{
	// pass Jump to the character
	Jump();
}

void AVeilstoneCharacter::DoJumpEnd()
{
	// pass StopJumping to the character
	StopJumping();
}
