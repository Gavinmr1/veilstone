// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Portal/VeilstonePortalCasterComponent.h"
#include "TimerManager.h"
#include "VeilstoneMagmaFlow.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USceneComponent;
class UVeilstoneSurfaceFlowComponent;

/** Portal-owned Magma field driven by the reusable surface-flow solver. */
UCLASS()
class VEILSTONE_API AVeilstoneMagmaFlow : public AActor
{
	GENERATED_BODY()

public:
	AVeilstoneMagmaFlow();

	/** Initializes and starts Magma from a captured portal target and aperture. */
	UFUNCTION(BlueprintCallable, Category="Elements|Magma")
	void InitializeFromPortalTarget(
		const FVeilstonePortalTarget& Target,
		float PortalWidth,
		float PortalHeight);

	/** Stops source injection and begins deterministic settling/cooling. */
	UFUNCTION(BlueprintCallable, Category="Elements|Magma|Lifecycle")
	void OnPortalClosed();

	/** Initializes from this actor's location and local +Z surface normal, then starts injection. */
	UFUNCTION(BlueprintCallable, Category="Elements|Magma|Development")
	bool StartFlowForTesting();

	UFUNCTION(BlueprintCallable, Category="Elements|Magma|Development")
	void StopFlowForTesting();

	UFUNCTION(BlueprintImplementableEvent, Category="Elements|Magma|Presentation")
	void OnMagmaStarted();

	UFUNCTION(BlueprintImplementableEvent, Category="Elements|Magma|Presentation")
	void OnMagmaCooling();

	UFUNCTION(BlueprintImplementableEvent, Category="Elements|Magma|Presentation")
	void OnMagmaStopped();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UVeilstoneSurfaceFlowComponent> SurfaceFlowComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UInstancedStaticMeshComponent> MagmaSurfaceInstances;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UInstancedStaticMeshComponent> MagmaFallInstances;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Magma|Visual")
	TObjectPtr<UMaterialInterface> MagmaMaterial;

	UPROPERTY(Transient, VisibleAnywhere, BlueprintReadOnly, Category="Elements|Magma|Visual")
	TObjectPtr<UMaterialInstanceDynamic> MagmaMaterialInstance;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Magma|Visual")
	FLinearColor HotColor = FLinearColor(1.0f, 0.08f, 0.01f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Magma|Visual")
	FLinearColor CrustColor = FLinearColor(0.06f, 0.025f, 0.015f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Magma|Visual", meta=(ClampMin="0.0"))
	float HotEmissiveStrength = 5.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Magma|Visual", meta=(ClampMin="0.0"))
	float FlowSpeed = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Magma|Visual", meta=(ClampMin="1.0"))
	float PatchOverlapScale = 1.08f;

	/** Minimum planar coverage retained by low-fill cells before overlap is applied. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Magma|Visual", meta=(ClampMin="0.1", ClampMax="1.0"))
	float MinimumPatchCoverageScale = 0.65f;

	/** Small presentation-only lift that prevents surface patches from z-fighting. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Magma|Visual", meta=(ClampMin="0.0", Units="cm"))
	float SurfaceVisualOffset = 0.75f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Magma|Visual", meta=(ClampMin="0.1", Units="cm"))
	float MinimumPatchThickness = 4.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Magma|Visual", meta=(ClampMin="0.1", Units="cm"))
	float MaximumPatchThickness = 12.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Magma|Visual", meta=(ClampMin="0.05"))
	float FallWidthFraction = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Magma|Damage", meta=(ClampMin="0.0"))
	float DamagePerSecond = 25.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Magma|Damage", meta=(ClampMin="0.01", Units="s"))
	float DamageInterval = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Magma|Damage", meta=(ClampMin="0.0", ClampMax="1.0"))
	float MinimumDamageFill = 0.10f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Magma|Damage")
	bool bDamageCharacters = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Magma|Lifecycle", meta=(ClampMin="0.0", Units="s"))
	float DamageDuringCoolingDuration = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Magma|Lifecycle", meta=(ClampMin="0.0", Units="s"))
	float CoolingDuration = 4.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Magma|Lifecycle", meta=(ClampMin="0.02", Units="s"))
	float CoolingUpdateInterval = 0.10f;

	/** Development-only convenience for manually placed solver test actors. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Magma|Development")
	bool bAutoStartForTesting = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Magma|Development", meta=(ClampMin="0.0", Units="cm"))
	float TestSourceWidth = 300.0f;

private:
	void StartInitializedFlow();
	void InitializeVisualMaterial();
	void HandleFlowUpdated();
	void RebuildVisualInstances(bool bForceUpdate = false);
	void UpdateMaterialParameters(float CoolingAlpha);
	void StartDamageTimer();
	void ApplyMagmaDamage();
	void UpdateCooling();
	void FinishCooling();

	FTimerHandle DamageTimerHandle;
	FTimerHandle CoolingTimerHandle;
	uint32 LastRenderedFlowRevision = MAX_uint32;
	float CoolingElapsed = 0.0f;
	bool bHasStarted = false;
	bool bIsCooling = false;
	bool bHasStopped = false;
	bool bDamageActive = false;
};
