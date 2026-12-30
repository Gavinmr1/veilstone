// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Portal/VeilstonePortalCasterComponent.h"
#include "TimerManager.h"
#include "VeilstoneFireVolume.generated.h"

class UBoxComponent;
class UPrimitiveComponent;
class USceneComponent;

UENUM(BlueprintType)
enum class EVeilstoneFireState : uint8
{
	Active,
	SuppressedByWater,
	Stopped
};

/** Continuous directional damage volume owned by a portal. */
UCLASS()
class VEILSTONE_API AVeilstoneFireVolume : public AActor
{
	GENERATED_BODY()

public:
	AVeilstoneFireVolume();

	/** Configures and starts Fire from a valid portal target. */
	UFUNCTION(BlueprintCallable, Category="Elements|Fire")
	void InitializeFromPortalTarget(
		const FVeilstonePortalTarget& Target,
		float PortalWidth,
		float PortalHeight);

	/** Stops Fire when its owning portal closes. */
	UFUNCTION(BlueprintCallable, Category="Elements|Fire|Lifecycle")
	void OnPortalClosed();

	/** Tests a Water sample against the actual oriented Fire volume. */
	bool EvaluateWaterContact(
		FVector WaterLocation,
		float WaterSampleRadius,
		float& OutProximityWeight,
		FVector& OutContactLocation) const;

	/** Applies one aggregate, bounded Water-contact sample for this update. */
	void ApplyWaterSuppression(
		float ContactStrength,
		FVector ContactLocation,
		float ContactDuration);

	UFUNCTION(BlueprintPure, Category="Elements|Fire|Water Interaction")
	bool IsSuppressedByWater() const
	{
		return FireState == EVeilstoneFireState::SuppressedByWater;
	}

	UFUNCTION(BlueprintImplementableEvent, Category="Elements|Fire|Presentation")
	void OnFireStarted();

	UFUNCTION(BlueprintImplementableEvent, Category="Elements|Fire|Presentation")
	void OnFireStopped();

	/** Fires once when sustained Water contact suppresses this Fire volume. */
	UFUNCTION(BlueprintImplementableEvent, Category="Elements|Fire|Presentation")
	void OnFireSuppressed(FVector WorldLocation);

	/** Fires once when Water contact has ended and this Fire volume becomes active again. */
	UFUNCTION(BlueprintImplementableEvent, Category="Elements|Fire|Presentation")
	void OnFireReignited();

	UFUNCTION(BlueprintImplementableEvent, Category="Elements|Fire|Presentation")
	void OnFireDamageApplied(AActor* DamagedActor, float DamageAmount);

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UBoxComponent> FireVolume;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Fire|Dimensions", meta=(ClampMin="0.0", Units="cm"))
	float FireWidth = 300.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Fire|Dimensions", meta=(ClampMin="0.0", Units="cm"))
	float FireHeight = 300.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Fire|Dimensions", meta=(ClampMin="0.0", Units="cm"))
	float FireLength = 600.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Fire|Damage", meta=(ClampMin="0.0"))
	float DamagePerSecond = 35.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Fire|Damage", meta=(ClampMin="0.01", Units="s"))
	float DamageInterval = 0.20f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Fire|Damage")
	bool bDamageCharacters = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Elements|Fire|Water Interaction")
	EVeilstoneFireState FireState = EVeilstoneFireState::Stopped;

	/** Suppression units accumulated per second at full aggregate Water contact. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Fire|Water Interaction", meta=(ClampMin="0.0"))
	float WaterSuppressionRate = 2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Fire|Water Interaction", meta=(ClampMin="0.01"))
	float WaterSuppressionThreshold = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Fire|Water Interaction", meta=(ClampMin="0.0", ClampMax="1.0"))
	float MinimumMeaningfulWaterContactStrength = 0.05f;

	/** Maximum gap between Water samples that still counts as continuous pre-suppression contact. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Fire|Water Interaction", meta=(ClampMin="0.02", Units="s"))
	float WaterContactContinuityGrace = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Fire|Water Interaction", meta=(ClampMin="0.05", Units="s"))
	float ReigniteDelay = 0.75f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Fire|Debug")
	bool bDebugDrawFireVolume = false;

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

	void RegisterEligibleOverlap(AActor* OtherActor);
	void RegisterExistingOverlaps();
	void ApplyFireDamage();
	void UpdateDamageTimerState();
	void StartHeatTimer();
	void HeatOverlappingIce();
	void EnterWaterSuppressedState(FVector ContactLocation);
	void ScheduleReignite();
	void HandleReigniteTimer();
	void RegisterActiveInteraction();
	void UnregisterActiveInteraction();

	FVector FireDirection = FVector::ZeroVector;
	TSet<TWeakObjectPtr<AActor>> OverlappingDamageTargets;
	FTimerHandle DamageTimerHandle;
	FTimerHandle HeatTimerHandle;
	FTimerHandle ReigniteTimerHandle;
	float AccumulatedWaterSuppression = 0.0f;
	double LastMeaningfulWaterContactTime = -1.0;
	bool bHasStarted = false;
};
