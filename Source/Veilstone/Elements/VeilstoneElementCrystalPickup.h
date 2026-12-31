// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Elements/VeilstoneElement.h"
#include "GameFramework/Actor.h"
#include "VeilstoneElementCrystalPickup.generated.h"

class AVeilstoneCharacter;
class UPrimitiveComponent;
class USceneComponent;
class USphereComponent;
class UStaticMeshComponent;

/** Collectible crystal that unlocks one element for a Veilstone character. */
UCLASS()
class VEILSTONE_API AVeilstoneElementCrystalPickup : public AActor
{
	GENERATED_BODY()

public:
	AVeilstoneElementCrystalPickup();

	/** Called after a character successfully unlocks this crystal's element. */
	UFUNCTION(BlueprintImplementableEvent, Category="Elements|Unlocks|Presentation")
	void OnCrystalCollected(AVeilstoneCharacter* Character);

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UStaticMeshComponent> CrystalMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<USphereComponent> PickupSphere;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Elements|Unlocks")
	EVeilstoneElement Element = EVeilstoneElement::Wind;

private:
	FTransform RestPose;
	float HoverTime = 0;

	UFUNCTION()
	void HandlePickupBeginOverlap(
		UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComponent,
		int32 OtherBodyIndex,
		bool bFromSweep,
		const FHitResult& SweepResult);
};
