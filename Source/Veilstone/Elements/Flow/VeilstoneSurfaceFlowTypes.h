// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "VeilstoneSurfaceFlowTypes.generated.h"

/** Data-only sample of material resting on a world surface. */
USTRUCT(BlueprintType)
struct FVeilstoneSurfaceFlowCell
{
	GENERATED_BODY()

	/** Stable identity assigned when the cell is first created. */
	UPROPERTY(BlueprintReadOnly, Category="Surface Flow")
	int32 Id = INDEX_NONE;

	/** Quantized spatial key used to prevent duplicate cells. */
	UPROPERTY(BlueprintReadOnly, Category="Surface Flow")
	FIntVector Key = FIntVector(0, 0, 0);

	UPROPERTY(BlueprintReadOnly, Category="Surface Flow")
	FVector WorldPosition = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Surface Flow")
	FVector SurfaceNormal = FVector::UpVector;

	/** Approximate material units currently stored in this cell. */
	UPROPERTY(BlueprintReadOnly, Category="Surface Flow")
	float MaterialAmount = 0.0f;

	/** Last dominant material-transfer direction. */
	UPROPERTY(BlueprintReadOnly, Category="Surface Flow")
	FVector FlowDirection = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Surface Flow")
	float SimulationAge = 0.0f;

	/** True when this cell was reached through a downward ledge transition. */
	UPROPERTY(BlueprintReadOnly, Category="Surface Flow")
	bool bFallingTransition = false;

	/** Upper endpoint used by renderers when this cell was reached through a fall. */
	UPROPERTY(BlueprintReadOnly, Category="Surface Flow")
	FVector TransitionStartPosition = FVector::ZeroVector;
};

/** Internal candidate produced by connected-surface discovery. */
struct FVeilstoneSurfaceFlowNeighbor
{
	FIntVector Key = FIntVector(0, 0, 0);
	FVector WorldPosition = FVector::ZeroVector;
	FVector SurfaceNormal = FVector::UpVector;
	FVector TransferDirection = FVector::ZeroVector;
	float TransferWeight = 0.0f;
	bool bFallingTransition = false;
	FVector TransitionStartPosition = FVector::ZeroVector;
};

/** Internal tangent direction and its gravity-derived transfer weight. */
struct FVeilstoneSurfaceFlowDirection
{
	FVector Direction = FVector::ZeroVector;
	float Weight = 0.0f;
	bool bGravityRelease = false;
};

/** Native-owner tuning profile for the reusable surface-flow simulation. */
struct FVeilstoneSurfaceFlowTuning
{
	float GridSize = 50.0f;
	float SimulationInterval = 0.10f;
	float SourceInjectionRate = 4.0f;
	float TransferFractionPerStep = 0.45f;
	float RetainedMaterialAmount = 0.05f;
	float MinimumFlowAmount = 0.02f;
	float MinimumTransferAmount = 0.005f;
	float PostSourceSettlingDuration = 1.5f;
	float DownhillFlowBias = 4.0f;
	float SidewaysFlowWeight = 0.25f;
	float MaximumDropSearchDistance = 600.0f;
	int32 MaxCells = 250;
	int32 MaxNewCellsPerStep = 12;
	float MaximumSimulationDistanceFromSource = 2000.0f;
};
