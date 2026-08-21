// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Portal/VeilstonePortalCasterComponent.h"
#include "VeilstoneWindVolume.generated.h"

class ACharacter;
class UBoxComponent;
class UPrimitiveComponent;
class USceneComponent;

/** Continuous directional force volume owned by a portal. */
UCLASS()
class VEILSTONE_API AVeilstoneWindVolume : public AActor
{
	GENERATED_BODY()

public:
	AVeilstoneWindVolume();
	virtual void Tick(float DeltaSeconds) override;

	/** Configures and starts Wind from a valid portal target. */
	UFUNCTION(BlueprintCallable, Category="Elements|Wind")
	void InitializeFromPortalTarget(
		const FVeilstonePortalTarget& Target,
		float PortalWidth,
		float PortalHeight);

	/** Stops Wind when its owning portal closes. */
	UFUNCTION(BlueprintCallable, Category="Elements|Wind|Lifecycle")
	void OnPortalClosed();

	UFUNCTION(BlueprintImplementableEvent, Category="Elements|Wind|Presentation")
	void OnWindStarted();

	UFUNCTION(BlueprintImplementableEvent, Category="Elements|Wind|Presentation")
	void OnWindStopped();

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UBoxComponent> WindVolume;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Wind|Dimensions", meta=(ClampMin="0.0", Units="cm"))
	float WindWidth = 300.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Wind|Dimensions", meta=(ClampMin="0.0", Units="cm"))
	float WindHeight = 300.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Wind|Dimensions", meta=(ClampMin="0.0", Units="cm"))
	float WindLength = 800.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Wind|Force", meta=(ClampMin="0.0"))
	float PhysicsForce = 250000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Wind|Force", meta=(ClampMin="0.0"))
	float CharacterForce = 350000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Wind|Force", meta=(ClampMin="0.0"))
	float GroundedHorizontalForceScale = 0.90f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Wind|Force", meta=(ClampMin="0.0"))
	float VerticalForceScale = 0.50f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Wind|Force", meta=(ClampMin="0.0"))
	float GroundedEntryImpulse = 250.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Wind|Force")
	bool bAffectPhysicsObjects = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Wind|Force")
	bool bAffectCharacters = true;

	/** Temporarily visualizes the runtime Wind volume and direction for PIE diagnosis. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Wind|Debug")
	bool bDebugDrawWindVolume = false;

private:
	UFUNCTION()
	void HandleVolumeBeginOverlap(
		UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComponent,
		int32 OtherBodyIndex,
		bool bFromSweep,
		const FHitResult& SweepResult);

	UFUNCTION()
	void HandleVolumeEndOverlap(
		UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComponent,
		int32 OtherBodyIndex);

	void RegisterEligibleOverlap(AActor* OtherActor, UPrimitiveComponent* OtherComponent);
	void RegisterExistingOverlaps();
	void ApplyWindForces();
	void UpdateTickState();
	bool HasTrackedOverlaps() const;

	FVector WindDirection = FVector::ZeroVector;
	TSet<TWeakObjectPtr<UPrimitiveComponent>> OverlappingPhysicsComponents;
	TSet<TWeakObjectPtr<ACharacter>> OverlappingCharacters;
	bool bHasStarted = false;
	bool bHasStopped = false;
};
