// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Portal/VeilstonePortalCasterComponent.h"
#include "TimerManager.h"
#include "VeilstoneWaterFlow.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USceneComponent;
class UVeilstoneSurfaceFlowComponent;

/** Portal or reaction Water field driven by the reusable surface-flow solver. */
UCLASS()
class VEILSTONE_API AVeilstoneWaterFlow : public AActor
{
	GENERATED_BODY()

public:
	AVeilstoneWaterFlow();

	/** Start a finite source on the supported surface below a reaction. */
	void InitializeFromReactionSource(const FVector& Origin, float Width, float Height, double VolumeCm3);

	/** Initializes and starts Water from a captured portal target and aperture. */
	UFUNCTION(BlueprintCallable, Category="Elements|Water")
	void InitializeFromPortalTarget(
		const FVeilstonePortalTarget& Target,
		float PortalWidth,
		float PortalHeight);

	/** Stops source injection and begins the short Water drain lifecycle. */
	UFUNCTION(BlueprintCallable, Category="Elements|Water|Lifecycle")
	void OnPortalClosed();

	/** Initializes from this actor's location and local +Z surface normal for development testing. */
	UFUNCTION(BlueprintCallable, Category="Elements|Water|Development")
	bool StartFlowForTesting();

	UFUNCTION(BlueprintCallable, Category="Elements|Water|Development")
	void StopFlowForTesting();

	UFUNCTION(BlueprintImplementableEvent, Category="Elements|Water|Presentation")
	void OnWaterStarted();

	UFUNCTION(BlueprintImplementableEvent, Category="Elements|Water|Presentation")
	void OnWaterDraining();

	UFUNCTION(BlueprintImplementableEvent, Category="Elements|Water|Presentation")
	void OnWaterStopped();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UVeilstoneSurfaceFlowComponent> SurfaceFlowComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UInstancedStaticMeshComponent> WaterSurfaceInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UInstancedStaticMeshComponent> WaterFallInstances;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Water|Visual")
	TObjectPtr<UMaterialInterface> WaterMaterial;

	UPROPERTY(Transient, VisibleAnywhere, BlueprintReadOnly, Category="Elements|Water|Visual")
	TObjectPtr<UMaterialInstanceDynamic> WaterMaterialInstance;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Water|Visual")
	FLinearColor WaterColor = FLinearColor(0.05f, 0.35f, 0.75f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Water|Visual")
	FLinearColor DeepWaterColor = FLinearColor(0.01f, 0.08f, 0.25f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Water|Visual", meta=(ClampMin="0.0", ClampMax="1.0"))
	float WaterOpacity = 0.65f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Water|Visual", meta=(ClampMin="0.0"))
	float FlowSpeed = 2.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Water|Visual", meta=(ClampMin="0.0"))
	float FillStrength = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Water|Visual", meta=(ClampMin="1.0"))
	float PatchOverlapScale = 1.12f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Water|Visual", meta=(ClampMin="0.1", ClampMax="1.0"))
	float MinimumPatchCoverageScale = 0.50f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Water|Visual", meta=(ClampMin="0.0", Units="cm"))
	float SurfaceVisualOffset = 0.50f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Water|Visual", meta=(ClampMin="0.1", Units="cm"))
	float MinimumPatchThickness = 2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Water|Visual", meta=(ClampMin="0.1", Units="cm"))
	float MaximumPatchThickness = 7.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Water|Visual", meta=(ClampMin="0.05"))
	float FallWidthFraction = 0.30f;

	/** Continuous-equivalent force integrated into fixed-interval character impulses. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Water|Force", meta=(ClampMin="0.0"))
	float CharacterForce = 180000.0f;

	/** Continuous-equivalent force integrated into fixed-interval physics impulses. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Water|Force", meta=(ClampMin="0.0"))
	float PhysicsForce = 250000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Water|Force", meta=(ClampMin="0.0"))
	float MaximumWaterForce = 300000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Water|Force", meta=(ClampMin="0.0", ClampMax="1.0"))
	float MinimumFillForForce = 0.08f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Water|Force", meta=(ClampMin="0.02", Units="s"))
	float ForceUpdateInterval = 0.10f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Water|Force", meta=(ClampMin="1"))
	int32 MaxForceQueryCells = 128;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Water|Force", meta=(ClampMin="1.0", Units="cm"))
	float ForceQueryHalfHeight = 70.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Water|Force", meta=(ClampMin="1.0", Units="cm"))
	float FallForceRadius = 40.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Water|Force", meta=(ClampMin="1.0"))
	float SourceForceMultiplier = 1.50f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Water|Force", meta=(ClampMin="0.0", Units="cm"))
	float SourceForceRadius = 150.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Water|Force", meta=(ClampMin="0.0", ClampMax="1.0"))
	float SourceDirectionBlend = 0.65f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Water|Magma Interaction", meta=(ClampMin="0.1"))
	float MagmaContactRadiusScale = 0.70f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Water|Magma Interaction", meta=(ClampMin="0.0", ClampMax="1.0"))
	float MinimumWaterFillForMagmaContact = 0.08f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Water|Magma Interaction", meta=(ClampMin="1"))
	int32 MaxMagmaInteractionCells = 128;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Water|Fire Interaction", meta=(ClampMin="0.1"))
	float FireContactRadiusScale = 0.55f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Water|Fire Interaction", meta=(ClampMin="0.0", ClampMax="1.0"))
	float MinimumWaterFillForFireContact = 0.08f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Water|Fire Interaction", meta=(ClampMin="1"))
	int32 MaxFireInteractionCells = 128;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Water|Fire Interaction", meta=(ClampMin="1"))
	int32 MaxFireInteractionActors = 32;

	/** Approximate number of fully contacting Water-cell samples needed for full suppression strength. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Water|Fire Interaction", meta=(ClampMin="1.0"))
	float FireContactSamplesForFullStrength = 2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Water|Lifecycle", meta=(ClampMin="0.0", Units="s"))
	float PostSourceDrainDuration = 2.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Water|Lifecycle", meta=(ClampMin="0.02", Units="s"))
	float DrainUpdateInterval = 0.05f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Water|Development")
	bool bAutoStartForTesting = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Water|Development", meta=(ClampMin="0.0", Units="cm"))
	float TestSourceWidth = 300.0f;

private:
	void StartInitializedFlow();
	void BeginFiniteRetention();
	void BeginDrain();
	void InitializeVisualMaterial();
	void HandleFlowUpdated();
	void RebuildVisualInstances(bool bForceUpdate = false);
	void UpdateMaterialParameters(float DrainAlpha);
	void StartForceTimer();
	void ApplyWaterForces();
	void ProcessMagmaContacts(float StepDuration);
	void ProcessFireContacts(float StepDuration);
	void UpdateDrain();
	void FinishDrain();
	float GetDrainStrength() const;
	void RegisterActiveFlow();
	void UnregisterActiveFlow();

	FTimerHandle ForceTimerHandle;
	FTimerHandle RetentionTimerHandle;
	FTimerHandle DrainTimerHandle;
	FVector SourceDirection = FVector::UpVector;
	uint32 LastRenderedFlowRevision = MAX_uint32;
	float DrainElapsed = 0.0f;
	bool bHasStarted = false;
	bool bIsDraining = false;
	bool bHasStopped = false;
};
