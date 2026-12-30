// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "Elements/Flow/VeilstoneSurfaceFlowTypes.h"
#include "TimerManager.h"
#include "VeilstoneSurfaceFlowComponent.generated.h"

DECLARE_MULTICAST_DELEGATE(FOnVeilstoneSurfaceFlowUpdated);

/**
 * Fixed-step, data-only material flow across connected static world surfaces.
 * Gameplay effects and visual rendering intentionally live outside this component.
 */
UCLASS(ClassGroup=(Veilstone), meta=(BlueprintSpawnableComponent))
class VEILSTONE_API UVeilstoneSurfaceFlowComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UVeilstoneSurfaceFlowComponent();

	/** Finds the source surface and creates source cells without starting injection. */
	UFUNCTION(BlueprintCallable, Category="Elements|Surface Flow")
	bool InitializeSource(
		FVector WorldLocation,
		FVector WorldSurfaceNormal,
		float InSourceWidth,
		AActor* InSourceActorToIgnore);

	/** A supplied volume replaces continuous injection with a finite material budget. */
	bool InitializeSourceArea(
		FVector WorldLocation,
		FVector WorldSurfaceNormal,
		FVector SourceWidthAxis,
		FVector SourceHeightAxis,
		float InSourceWidth,
		float InSourceHeight,
		AActor* InSourceActorToIgnore,
		TOptional<double> VolumeCm3 = {});

	/** Begins fixed-step material injection and simulation. */
	UFUNCTION(BlueprintCallable, Category="Elements|Surface Flow")
	void StartSource();

	/** Keep transferring an exhausted finite field until its owner calls StopSource. */
	void RetainFiniteMaterial();

	/** Stops injection while allowing the existing finite material to settle briefly. */
	UFUNCTION(BlueprintCallable, Category="Elements|Surface Flow")
	void StopSource();

	/** Stops simulation and removes all data-only flow cells. */
	UFUNCTION(BlueprintCallable, Category="Elements|Surface Flow")
	void ClearFlow();

	/** Copies cells containing a visible/useful amount for a future renderer. */
	UFUNCTION(BlueprintPure, Category="Elements|Surface Flow")
	void GetActiveFlowCells(TArray<FVeilstoneSurfaceFlowCell>& OutCells) const;

	/** Uses the quantized cell map for a bounded local active-cell query. */
	void FindActiveCellsWithinRadius(
		FVector WorldLocation,
		float Radius,
		int32 MaxResults,
		TArray<FVeilstoneSurfaceFlowCell>& OutCells) const;

	/** Returns the current cell stored at an exact quantized key. */
	bool GetCellBySpatialKey(FIntVector SpatialKey, FVeilstoneSurfaceFlowCell& OutCell) const;

	const TArray<FVeilstoneSurfaceFlowCell>& GetFlowCells() const { return FlowCells; }
	bool IsSourceActive() const { return bSourceActive; }
	bool IsFiniteSourceExhausted() const { return RemainingMaterial.IsSet() && RemainingMaterial.GetValue() <= 0.f; }
	float GetGridSize() const { return FMath::Max(10.0f, GridSize); }

	/** Resolve an elevated source using the same support rules and drop budget as surface flow. */
	bool FindSourceSupportBelow(const FVector& Origin, FHitResult& OutHit) const;
	uint32 GetFlowRevision() const { return FlowRevision; }
	FOnVeilstoneSurfaceFlowUpdated& OnFlowUpdated() { return FlowUpdatedDelegate; }

	/** Applies a bounded native tuning profile without changing Blueprint editability. */
	void ApplyTuningProfile(const FVeilstoneSurfaceFlowTuning& Tuning);

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Surface Flow|Simulation", meta=(ClampMin="10.0", Units="cm"))
	float GridSize = 50.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Surface Flow|Simulation", meta=(ClampMin="0.01", Units="s"))
	float SimulationInterval = 0.10f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Surface Flow|Source", meta=(ClampMin="0.0"))
	float SourceInjectionRate = 4.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Surface Flow|Simulation", meta=(ClampMin="0.0", ClampMax="1.0"))
	float TransferFractionPerStep = 0.45f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Surface Flow|Simulation", meta=(ClampMin="0.0"))
	float RetainedMaterialAmount = 0.05f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Surface Flow|Simulation", meta=(ClampMin="0.0"))
	float MinimumFlowAmount = 0.02f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Surface Flow|Simulation", meta=(ClampMin="0.0"))
	float MinimumTransferAmount = 0.005f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Surface Flow|Simulation", meta=(ClampMin="0.0", Units="s"))
	float PostSourceSettlingDuration = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Surface Flow|Gravity", meta=(ClampMin="0.0"))
	float DownhillFlowBias = 4.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Surface Flow|Gravity", meta=(ClampMin="0.0"))
	float SidewaysFlowWeight = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Surface Flow|Geometry", meta=(ClampMin="0.0", Units="cm"))
	float SurfaceProbeHeight = 20.0f;

	/** Collision-probe offset used only while acquiring the initial source surface. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Surface Flow|Source", meta=(ClampMin="0.0", Units="cm"))
	float SourceSurfaceProbeOffset = 8.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Surface Flow|Geometry", meta=(ClampMin="0.0", Units="cm"))
	float SurfaceProbeDepth = 35.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Surface Flow|Geometry", meta=(ClampMin="0.0", Units="cm"))
	float MaximumDropSearchDistance = 600.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Surface Flow|Geometry", meta=(ClampMin="0.0", Units="cm"))
	float MaximumStepUpHeight = 10.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Surface Flow|Geometry", meta=(ClampMin="0.0", Units="cm"))
	float SurfaceOffset = 2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Surface Flow|Safety", meta=(ClampMin="1"))
	int32 MaxCells = 250;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Surface Flow|Safety", meta=(ClampMin="1"))
	int32 MaxNewCellsPerStep = 12;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Surface Flow|Safety", meta=(ClampMin="0.0", Units="cm"))
	float MaximumSimulationDistanceFromSource = 2000.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Surface Flow|Debug")
	bool bDebugDrawFlow = false;

private:
	void RunSimulationStep();
	void EnsureSimulationTimer();
	bool InjectSourceMaterial(float StepDuration);
	bool TransferMaterial(float StepDuration);
	void DiscoverNeighbors(
		const FVeilstoneSurfaceFlowCell& Cell,
		TArray<FVeilstoneSurfaceFlowNeighbor>& OutNeighbors) const;
	void BuildFlowDirections(
		const FVeilstoneSurfaceFlowCell& Cell,
		TArray<FVeilstoneSurfaceFlowDirection>& OutDirections) const;
	bool ResolveNeighbor(
		const FVeilstoneSurfaceFlowCell& Cell,
		const FVeilstoneSurfaceFlowDirection& FlowDirection,
		FVeilstoneSurfaceFlowNeighbor& OutNeighbor) const;
	bool TraceSupportSurface(const FVector& TraceStart, const FVector& TraceEnd, FHitResult& OutHit) const;
	bool FindInitialSourceSupport(
		const FVector& CandidatePosition,
		const FVector& PreferredNormal,
		float ProbeDepth,
		FHitResult& OutHit) const;
	bool FindSupportAlongNormal(
		const FVector& CandidatePosition,
		const FVector& PreferredNormal,
		float ProbeDepth,
		FHitResult& OutHit) const;
	int32 FindOrAddCell(
		const FVector& WorldPosition,
		const FVector& WorldSurfaceNormal,
		bool bFallingTransition);
	FIntVector MakeCellKey(const FVector& WorldPosition) const;
	void DrawFlowDebug() const;
	FVector GetWorldGravity() const;
	void NotifyFlowUpdated();

	TArray<FVeilstoneSurfaceFlowCell> FlowCells;
	TMap<FIntVector, int32> CellIndexByKey;
	TArray<FIntVector> SourceCellKeys;
	TOptional<float> RemainingMaterial;
	TWeakObjectPtr<AActor> SourceActorToIgnore;
	FOnVeilstoneSurfaceFlowUpdated FlowUpdatedDelegate;
	FTimerHandle SimulationTimerHandle;
	FVector SourceWorldPosition = FVector::ZeroVector;
	FVector SourceSurfaceNormal = FVector::UpVector;
	float SourceWidth = 0.0f;
	float SourceHeight = 0.0f;
	int32 NextCellId = 0;
	int32 RemainingSettlingSteps = 0;
	uint32 FlowRevision = 0;
	bool bSourceInitialized = false;
	bool bSourceActive = false;
	bool bRetainingMaterial = false;
};
