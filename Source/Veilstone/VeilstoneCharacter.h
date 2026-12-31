// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Elements/VeilstoneElement.h"
#include "GameFramework/Character.h"
#include "Logging/LogMacros.h"
#include "VeilstoneCharacter.generated.h"

class UInputComponent;
class USkeletalMeshComponent;
class UCameraComponent;
class UInputAction;
class UVeilstonePortalCasterComponent;
struct FInputActionValue;

DECLARE_LOG_CATEGORY_EXTERN(LogTemplateCharacter, Log, All);

/**
 *  A basic first person character
 */
UCLASS(abstract)
class AVeilstoneCharacter : public ACharacter
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, Category="Presentation")
	TObjectPtr<class UVeilstoneStaffPresentation> StaffPresentation;

	/** Pawn mesh: first person view (arms; seen only by self) */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	USkeletalMeshComponent* FirstPersonMesh;

	/** First person camera */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	UCameraComponent* FirstPersonCameraComponent;

	/** Finds valid portal placement targets in the character's view. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	UVeilstonePortalCasterComponent* PortalCasterComponent;

protected:

	/** Jump Input Action */
	UPROPERTY(EditAnywhere, Category ="Input")
	UInputAction* JumpAction;

	/** Move Input Action */
	UPROPERTY(EditAnywhere, Category ="Input")
	UInputAction* MoveAction;

	/** Look Input Action */
	UPROPERTY(EditAnywhere, Category ="Input")
	class UInputAction* LookAction;

	/** Mouse Look Input Action */
	UPROPERTY(EditAnywhere, Category ="Input")
	class UInputAction* MouseLookAction;

	/** Cast Portal Input Action */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Portal|Input")
	TObjectPtr<UInputAction> CastPortalAction;

	/** Select Ice Input Action */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Elements|Input")
	TObjectPtr<UInputAction> SelectIceAction;

	/** Select Wind Input Action */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Elements|Input")
	TObjectPtr<UInputAction> SelectWindAction;

	/** Select Fire Input Action */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Elements|Input")
	TObjectPtr<UInputAction> SelectFireAction;

	/** Select Magma Input Action */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Elements|Input")
	TObjectPtr<UInputAction> SelectMagmaAction;

	/** Select Water Input Action */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Elements|Input")
	TObjectPtr<UInputAction> SelectWaterAction;

	/** Element used by the next portal cast. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Elements|Selection", meta=(AllowPrivateAccess="true"))
	EVeilstoneElement SelectedElement = EVeilstoneElement::Ice;

	/** Elements currently available for player selection. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Elements|Unlocks", meta=(AllowPrivateAccess="true"))
	TSet<EVeilstoneElement> UnlockedElements;
	
public:
	AVeilstoneCharacter();

protected:

	/** Called from Input Actions for movement input */
	void MoveInput(const FInputActionValue& Value);

	/** Called from Input Actions for looking input */
	void LookInput(const FInputActionValue& Value);

	/** Finds and reports a portal target for the current view. */
	void CastPortal();

	/** Selects Ice for subsequent portal casts. */
	void SelectIce();

	/** Selects Wind for subsequent portal casts. */
	void SelectWind();

	/** Selects Fire for subsequent portal casts. */
	void SelectFire();

	/** Selects Magma for subsequent portal casts. */
	void SelectMagma();

	/** Selects Water for subsequent portal casts. */
	void SelectWater();

	/** Handles aim inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoAim(float Yaw, float Pitch);

	/** Handles move inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoMove(float Right, float Forward);

	/** Handles jump start inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoJumpStart();

	/** Handles jump end inputs from either controls or UI interfaces */
	UFUNCTION(BlueprintCallable, Category="Input")
	virtual void DoJumpEnd();

protected:

	/** Set up input action bindings */
	virtual void SetupPlayerInputComponent(UInputComponent* InputComponent) override;
	

public:
	/** Returns the element that will be used for the next portal cast. */
	UFUNCTION(BlueprintPure, Category="Elements|Selection")
	EVeilstoneElement GetSelectedElement() const { return SelectedElement; }

	/** Changes the element used by subsequent casts without affecting existing portals. */
	void SelectElement(EVeilstoneElement NewElement);

	/** Returns whether the element is currently available for selection. */
	UFUNCTION(BlueprintPure, Category="Elements|Unlocks")
	bool IsElementUnlocked(EVeilstoneElement Element) const;

	/** Unlocks an element once and reports whether the collection changed. */
	UFUNCTION(BlueprintCallable, Category="Elements|Unlocks")
	bool UnlockElement(EVeilstoneElement Element);

	/** Called when the selected element actually changes. */
	UFUNCTION(BlueprintImplementableEvent, Category="Elements|Selection")
	void OnSelectedElementChanged(EVeilstoneElement NewElement);

	/** Called when an element is newly unlocked. */
	UFUNCTION(BlueprintImplementableEvent, Category="Elements|Unlocks")
	void OnElementUnlocked(EVeilstoneElement Element);

	/** Returns the first person mesh **/
	USkeletalMeshComponent* GetFirstPersonMesh() const { return FirstPersonMesh; }

	/** Returns first person camera component **/
	UCameraComponent* GetFirstPersonCameraComponent() const { return FirstPersonCameraComponent; }

	/** Returns the portal targeting component. */
	UFUNCTION(BlueprintPure, Category="Portal|Targeting")
	UVeilstonePortalCasterComponent* GetPortalCasterComponent() const { return PortalCasterComponent; }

};

