// Copyright Epic Games, Inc. All Rights Reserved.

#include "Elements/Flow/VeilstoneSurfaceFlowComponent.h"

#include "CollisionQueryParams.h"
#include "Components/PrimitiveComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "Math/RotationMatrix.h"

namespace
{
struct FPendingFlowTransfer
{
	FVector WorldPosition = FVector::ZeroVector;
	FVector SurfaceNormal = FVector::UpVector;
	FVector WeightedDirection = FVector::ZeroVector;
	FVector TransitionStartPosition = FVector::ZeroVector;
	float MaterialAmount = 0.0f;
	bool bFallingTransition = false;
};

void BuildStableSurfaceBasis(const FVector& SurfaceNormal, FVector& OutTangentX, FVector& OutTangentY)
{
	OutTangentX = FVector::VectorPlaneProject(FVector::ForwardVector, SurfaceNormal).GetSafeNormal();
	if (OutTangentX.IsNearlyZero())
	{
		OutTangentX = FVector::VectorPlaneProject(FVector::RightVector, SurfaceNormal).GetSafeNormal();
	}

	OutTangentY = FVector::CrossProduct(SurfaceNormal, OutTangentX).GetSafeNormal();
}

bool IsKeyBefore(const FIntVector& Left, const FIntVector& Right)
{
	if (Left.X != Right.X)
	{
		return Left.X < Right.X;
	}
	if (Left.Y != Right.Y)
	{
		return Left.Y < Right.Y;
	}
	return Left.Z < Right.Z;
}
}

UVeilstoneSurfaceFlowComponent::UVeilstoneSurfaceFlowComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UVeilstoneSurfaceFlowComponent::ApplyTuningProfile(const FVeilstoneSurfaceFlowTuning& Tuning)
{
	GridSize = FMath::Max(10.0f, Tuning.GridSize);
	SimulationInterval = FMath::Max(0.01f, Tuning.SimulationInterval);
	SourceInjectionRate = FMath::Max(0.0f, Tuning.SourceInjectionRate);
	TransferFractionPerStep = FMath::Clamp(Tuning.TransferFractionPerStep, 0.0f, 1.0f);
	RetainedMaterialAmount = FMath::Max(0.0f, Tuning.RetainedMaterialAmount);
	MinimumFlowAmount = FMath::Max(0.0f, Tuning.MinimumFlowAmount);
	MinimumTransferAmount = FMath::Max(0.0f, Tuning.MinimumTransferAmount);
	PostSourceSettlingDuration = FMath::Max(0.0f, Tuning.PostSourceSettlingDuration);
	DownhillFlowBias = FMath::Max(0.0f, Tuning.DownhillFlowBias);
	SidewaysFlowWeight = FMath::Max(0.0f, Tuning.SidewaysFlowWeight);
	MaximumDropSearchDistance = FMath::Max(0.0f, Tuning.MaximumDropSearchDistance);
	MaxCells = FMath::Max(1, Tuning.MaxCells);
	MaxNewCellsPerStep = FMath::Max(1, Tuning.MaxNewCellsPerStep);
	MaximumSimulationDistanceFromSource = FMath::Max(0.0f, Tuning.MaximumSimulationDistanceFromSource);
}

bool UVeilstoneSurfaceFlowComponent::InitializeSource(
	const FVector WorldLocation,
	const FVector WorldSurfaceNormal,
	const float InSourceWidth,
	AActor* InSourceActorToIgnore)
{
	const FVector RequestedNormal = WorldSurfaceNormal.GetSafeNormal();
	FVector SourceWidthAxis = FVector::CrossProduct(FVector::UpVector, RequestedNormal).GetSafeNormal();
	FVector SourceHeightAxis;
	if (SourceWidthAxis.IsNearlyZero())
	{
		BuildStableSurfaceBasis(RequestedNormal, SourceWidthAxis, SourceHeightAxis);
	}
	else
	{
		SourceHeightAxis = FVector::CrossProduct(RequestedNormal, SourceWidthAxis).GetSafeNormal();
	}

	return InitializeSourceArea(
		WorldLocation,
		WorldSurfaceNormal,
		SourceWidthAxis,
		SourceHeightAxis,
		InSourceWidth,
		0.0f,
		InSourceActorToIgnore);
}

bool UVeilstoneSurfaceFlowComponent::InitializeSourceArea(
	const FVector WorldLocation,
	const FVector WorldSurfaceNormal,
	const FVector SourceWidthAxis,
	const FVector SourceHeightAxis,
	const float InSourceWidth,
	const float InSourceHeight,
	AActor* InSourceActorToIgnore,
	const TOptional<double> VolumeCm3)
{
	ClearFlow();

	if (VolumeCm3.IsSet() && (!FMath::IsFinite(VolumeCm3.GetValue()) || VolumeCm3.GetValue() <= 0.0
		|| !FMath::IsFinite(InSourceWidth) || !FMath::IsFinite(InSourceHeight) || !FMath::IsFinite(GridSize)))
	{
		return false;
	}

	const FVector RequestedNormal = WorldSurfaceNormal.GetSafeNormal();
	if (!GetWorld()
		|| RequestedNormal.IsNearlyZero()
		|| RequestedNormal.ContainsNaN()
		|| WorldLocation.ContainsNaN())
	{
		return false;
	}

	SourceActorToIgnore = InSourceActorToIgnore;
	FHitResult SourceHit;
	if (!FindInitialSourceSupport(
		WorldLocation,
		RequestedNormal,
		FMath::Max(SurfaceProbeDepth, GridSize),
		SourceHit))
	{
		SourceActorToIgnore.Reset();
		return false;
	}

	SourceSurfaceNormal = SourceHit.ImpactNormal.GetSafeNormal();
	if (SourceSurfaceNormal.IsNearlyZero())
	{
		SourceActorToIgnore.Reset();
		return false;
	}

	SourceWorldPosition = SourceHit.ImpactPoint + SourceSurfaceNormal * FMath::Max(0.0f, SurfaceOffset);
	SourceWidth = FMath::Max(0.0f, InSourceWidth);
	SourceHeight = FMath::Max(0.0f, InSourceHeight);
	bSourceInitialized = true;

	FVector SourceLateral = FVector::VectorPlaneProject(SourceWidthAxis, SourceSurfaceNormal).GetSafeNormal();
	FVector SourceVertical = FVector::VectorPlaneProject(SourceHeightAxis, SourceSurfaceNormal).GetSafeNormal();
	if (SourceLateral.IsNearlyZero()
		|| SourceLateral.ContainsNaN()
		|| SourceVertical.IsNearlyZero()
		|| SourceVertical.ContainsNaN()
		|| FMath::Abs(FVector::DotProduct(SourceLateral, SourceVertical)) > 0.95f)
	{
		BuildStableSurfaceBasis(SourceSurfaceNormal, SourceLateral, SourceVertical);
	}

	const float SafeGridSize = FMath::Max(10.0f, GridSize);
	if (VolumeCm3.IsSet())
	{
		// At most nine samples per axis. Keep the center and symmetric whole-grid offsets.
		const auto CenteredSpan = [SafeGridSize](float Size)
		{
			return 2.f * SafeGridSize * FMath::FloorToInt(FMath::Min(4.f, 0.5f * Size / SafeGridSize));
		};
		SourceWidth = CenteredSpan(SourceWidth);
		SourceHeight = CenteredSpan(SourceHeight);
	}
	int32 WidthSampleCount = FMath::Clamp(
		FMath::CeilToInt(SourceWidth / SafeGridSize) + 1,
		1,
		FMath::Max(1, FMath::Min(MaxCells, 9)));
	int32 HeightSampleCount = SourceHeight > KINDA_SMALL_NUMBER
		? FMath::Clamp(
			FMath::CeilToInt(SourceHeight / SafeGridSize) + 1,
			1,
			FMath::Max(1, FMath::Min(MaxCells, 9)))
		: 1;
	const int32 MaximumSourceCells = FMath::Max(1, FMath::Min(MaxCells, 25));
	while (WidthSampleCount * HeightSampleCount > MaximumSourceCells)
	{
		if (WidthSampleCount >= HeightSampleCount && WidthSampleCount > 1)
		{
			--WidthSampleCount;
		}
		else if (HeightSampleCount > 1)
		{
			--HeightSampleCount;
		}
		else
		{
			break;
		}
	}

	if (VolumeCm3.IsSet())
	{
		WidthSampleCount -= (WidthSampleCount % 2 == 0) ? 1 : 0;
		HeightSampleCount -= (HeightSampleCount % 2 == 0) ? 1 : 0;
	}
	const auto SampleOffset = [&](float Span, float Alpha)
	{
		const float Offset = FMath::Lerp(-Span * 0.5f, Span * 0.5f, Alpha);
		if (!VolumeCm3.IsSet())
		{
			return Offset;
		}
		return FMath::Sign(Offset) * FMath::RoundToFloat(FMath::Abs(Offset) / SafeGridSize) * SafeGridSize;
	};
	for (int32 HeightIndex = 0; HeightIndex < HeightSampleCount; ++HeightIndex)
	{
		const float HeightAlpha = HeightSampleCount > 1
			? static_cast<float>(HeightIndex) / static_cast<float>(HeightSampleCount - 1)
			: 0.5f;
		const float VerticalOffset = SampleOffset(SourceHeight, HeightAlpha);
		for (int32 WidthIndex = 0; WidthIndex < WidthSampleCount; ++WidthIndex)
		{
			const float WidthAlpha = WidthSampleCount > 1
				? static_cast<float>(WidthIndex) / static_cast<float>(WidthSampleCount - 1)
				: 0.5f;
			const float LateralOffset = SampleOffset(SourceWidth, WidthAlpha);
			const FVector SamplePosition =
				SourceWorldPosition + SourceLateral * LateralOffset + SourceVertical * VerticalOffset;

			FHitResult SampleHit;
			if (!FindInitialSourceSupport(
				SamplePosition,
				SourceSurfaceNormal,
				FMath::Max(SurfaceProbeDepth, GridSize),
				SampleHit))
			{
				continue;
			}

			const FVector SupportedPosition =
				SampleHit.ImpactPoint + SampleHit.ImpactNormal.GetSafeNormal() * FMath::Max(0.0f, SurfaceOffset);
			const int32 CellIndex = FindOrAddCell(SupportedPosition, SampleHit.ImpactNormal, false);
			if (CellIndex != INDEX_NONE)
			{
				SourceCellKeys.AddUnique(FlowCells[CellIndex].Key);
			}
		}
	}

	if (SourceCellKeys.IsEmpty())
	{
		const int32 SourceCellIndex = FindOrAddCell(SourceWorldPosition, SourceSurfaceNormal, false);
		if (SourceCellIndex != INDEX_NONE)
		{
			SourceCellKeys.Add(FlowCells[SourceCellIndex].Key);
		}
	}

	if (SourceCellKeys.IsEmpty())
	{
		ClearFlow();
		return false;
	}

	// Only the unique, supported source cells exist before the first simulation step.
	if (VolumeCm3.IsSet())
	{
		const double Grid = SafeGridSize;
		const double Requested = VolumeCm3.GetValue() / (Grid * Grid * Grid);
		const float Budget = static_cast<float>(FMath::Min(Requested, static_cast<double>(MaxCells)));
		if (!FMath::IsFinite(Budget) || Budget <= 0.f)
		{
			ClearFlow();
			return false;
		}
		const float Initial = FMath::Min(Budget, static_cast<float>(FlowCells.Num()));
		RemainingMaterial = Budget - Initial;
		for (FVeilstoneSurfaceFlowCell& Cell : FlowCells)
		{
			Cell.MaterialAmount = Initial / FlowCells.Num();
		}
	}

	NotifyFlowUpdated();
	return true;
}

void UVeilstoneSurfaceFlowComponent::StartSource()
{
	if (!bSourceInitialized || SourceCellKeys.IsEmpty())
	{
		return;
	}

	bSourceActive = true;
	bRetainingMaterial = false;
	RemainingSettlingSteps = 0;
	EnsureSimulationTimer();
}

void UVeilstoneSurfaceFlowComponent::RetainFiniteMaterial()
{
	if (bSourceActive && IsFiniteSourceExhausted())
	{
		bSourceActive = false;
		bRetainingMaterial = true;
	}
}

void UVeilstoneSurfaceFlowComponent::StopSource()
{
	bSourceActive = false;
	bRetainingMaterial = false;
	if (!bSourceInitialized)
	{
		return;
	}

	const float SafeInterval = FMath::Max(0.01f, SimulationInterval);
	RemainingSettlingSteps = FMath::Max(0, FMath::CeilToInt(FMath::Max(0.0f, PostSourceSettlingDuration) / SafeInterval));
	if (RemainingSettlingSteps > 0)
	{
		EnsureSimulationTimer();
	}
	else if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SimulationTimerHandle);
	}
}

void UVeilstoneSurfaceFlowComponent::ClearFlow()
{
	const bool bHadFlowData = bSourceInitialized || !FlowCells.IsEmpty();
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SimulationTimerHandle);
	}

	FlowCells.Reset();
	CellIndexByKey.Reset();
	SourceCellKeys.Reset();
	RemainingMaterial.Reset();
	SourceActorToIgnore.Reset();
	SourceWorldPosition = FVector::ZeroVector;
	SourceSurfaceNormal = FVector::UpVector;
	SourceWidth = 0.0f;
	SourceHeight = 0.0f;
	NextCellId = 0;
	RemainingSettlingSteps = 0;
	bSourceInitialized = false;
	bSourceActive = false;
	bRetainingMaterial = false;
	if (bHadFlowData)
	{
		NotifyFlowUpdated();
	}
}

void UVeilstoneSurfaceFlowComponent::GetActiveFlowCells(
	TArray<FVeilstoneSurfaceFlowCell>& OutCells) const
{
	OutCells.Reset();
	for (const FVeilstoneSurfaceFlowCell& Cell : FlowCells)
	{
		if (Cell.MaterialAmount >= FMath::Max(0.0f, MinimumFlowAmount))
		{
			OutCells.Add(Cell);
		}
	}
}

void UVeilstoneSurfaceFlowComponent::FindActiveCellsWithinRadius(
	const FVector WorldLocation,
	const float Radius,
	const int32 MaxResults,
	TArray<FVeilstoneSurfaceFlowCell>& OutCells) const
{
	OutCells.Reset();
	if (WorldLocation.ContainsNaN() || Radius < 0.0f || MaxResults <= 0 || FlowCells.IsEmpty())
	{
		return;
	}

	constexpr int32 MaxSpatialQueryKeyRadius = 8;
	const float SafeGridSize = FMath::Max(10.0f, GridSize);
	const float RadiusSquared = FMath::Square(Radius);
	const int32 KeyRadius = FMath::Clamp(
		FMath::CeilToInt(Radius / SafeGridSize) + 1,
		0,
		MaxSpatialQueryKeyRadius);
	const FIntVector CenterKey = MakeCellKey(WorldLocation);
	for (int32 X = -KeyRadius; X <= KeyRadius; ++X)
	{
		for (int32 Y = -KeyRadius; Y <= KeyRadius; ++Y)
		{
			for (int32 Z = -KeyRadius; Z <= KeyRadius; ++Z)
			{
				const FIntVector CandidateKey = CenterKey + FIntVector(X, Y, Z);
				const int32* CellIndex = CellIndexByKey.Find(CandidateKey);
				if (!CellIndex || !FlowCells.IsValidIndex(*CellIndex))
				{
					continue;
				}

				const FVeilstoneSurfaceFlowCell& Cell = FlowCells[*CellIndex];
				if (Cell.MaterialAmount < FMath::Max(0.0f, MinimumFlowAmount)
					|| FVector::DistSquared(Cell.WorldPosition, WorldLocation) > RadiusSquared)
				{
					continue;
				}

				OutCells.Add(Cell);
				if (OutCells.Num() >= MaxResults)
				{
					return;
				}
			}
		}
	}
}

bool UVeilstoneSurfaceFlowComponent::GetCellBySpatialKey(
	const FIntVector SpatialKey,
	FVeilstoneSurfaceFlowCell& OutCell) const
{
	const int32* CellIndex = CellIndexByKey.Find(SpatialKey);
	if (!CellIndex || !FlowCells.IsValidIndex(*CellIndex))
	{
		return false;
	}

	OutCell = FlowCells[*CellIndex];
	return true;
}

void UVeilstoneSurfaceFlowComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearFlow();
	Super::EndPlay(EndPlayReason);
}

void UVeilstoneSurfaceFlowComponent::RunSimulationStep()
{
	if (!bSourceInitialized || !GetWorld())
	{
		ClearFlow();
		return;
	}

	const float SafeInterval = FMath::Max(0.01f, SimulationInterval);
	bool bInjectedMaterial = false;
	if (bSourceActive)
	{
		bInjectedMaterial = InjectSourceMaterial(SafeInterval);
	}

	const bool bTransferredMaterial = TransferMaterial(SafeInterval);
	if (bInjectedMaterial || bTransferredMaterial || (bSourceActive && IsFiniteSourceExhausted()))
	{
		NotifyFlowUpdated();
	}
	if (bDebugDrawFlow)
	{
		DrawFlowDebug();
	}

	if (bSourceActive || bRetainingMaterial)
	{
		return;
	}

	RemainingSettlingSteps = FMath::Max(0, RemainingSettlingSteps - 1);
	if (RemainingSettlingSteps <= 0 || !bTransferredMaterial)
	{
		GetWorld()->GetTimerManager().ClearTimer(SimulationTimerHandle);
	}
}

void UVeilstoneSurfaceFlowComponent::EnsureSimulationTimer()
{
	UWorld* World = GetWorld();
	if (!World || World->GetTimerManager().IsTimerActive(SimulationTimerHandle))
	{
		return;
	}

	const float SafeInterval = FMath::Max(0.01f, SimulationInterval);
	World->GetTimerManager().SetTimer(
		SimulationTimerHandle,
		this,
		&UVeilstoneSurfaceFlowComponent::RunSimulationStep,
		SafeInterval,
		true);
}

bool UVeilstoneSurfaceFlowComponent::InjectSourceMaterial(const float StepDuration)
{
	TArray<int32> ValidSourceIndices;
	for (const FIntVector& SourceKey : SourceCellKeys)
	{
		if (const int32* CellIndex = CellIndexByKey.Find(SourceKey))
		{
			ValidSourceIndices.Add(*CellIndex);
		}
	}

	if (ValidSourceIndices.IsEmpty())
	{
		return false;
	}

	float InjectedAmount = FMath::Max(0.0f, SourceInjectionRate) * FMath::Max(0.0f, StepDuration);
	if (RemainingMaterial.IsSet())
	{
		// Deposit a layer per step, with a minimum batch for narrow or partly supported sources.
		// Raw material can stack while spreading. Gameplay and rendering clamp fill to one.
		const int32 Batch = FMath::Max(ValidSourceIndices.Num(), MaxNewCellsPerStep);
		InjectedAmount = FMath::Min(RemainingMaterial.GetValue(), static_cast<float>(Batch));
		RemainingMaterial.GetValue() -= InjectedAmount;
	}
	if (InjectedAmount <= 0.0f)
	{
		return false;
	}
	const float AmountPerSourceCell = InjectedAmount / static_cast<float>(ValidSourceIndices.Num());
	for (const int32 CellIndex : ValidSourceIndices)
	{
		FlowCells[CellIndex].MaterialAmount += AmountPerSourceCell;
	}
	return true;
}

bool UVeilstoneSurfaceFlowComponent::TransferMaterial(const float StepDuration)
{
	if (FlowCells.IsEmpty())
	{
		return false;
	}

	TMap<FIntVector, FPendingFlowTransfer> PendingTransfers;
	TSet<FIntVector> PendingNewCellKeys;
	const int32 ExistingCellCount = FlowCells.Num();
	bool bTransferredAnyMaterial = false;

	for (int32 CellIndex = 0; CellIndex < ExistingCellCount; ++CellIndex)
	{
		FVeilstoneSurfaceFlowCell& Cell = FlowCells[CellIndex];
		const float SafeMinimumTransferAmount = FMath::Max(KINDA_SMALL_NUMBER, MinimumTransferAmount);
		const float TransferableAmount = FMath::Max(0.0f, Cell.MaterialAmount - FMath::Max(0.0f, RetainedMaterialAmount));
		const float TransferBudget = TransferableAmount * FMath::Clamp(TransferFractionPerStep, 0.0f, 1.0f);
		if (TransferBudget < SafeMinimumTransferAmount)
		{
			continue;
		}

		TArray<FVeilstoneSurfaceFlowNeighbor> Neighbors;
		DiscoverNeighbors(Cell, Neighbors);
		float TotalWeight = 0.0f;
		for (const FVeilstoneSurfaceFlowNeighbor& Neighbor : Neighbors)
		{
			const bool bNeedsNewCell =
				!CellIndexByKey.Contains(Neighbor.Key)
				&& !PendingNewCellKeys.Contains(Neighbor.Key);
			if (bNeedsNewCell
				&& (FlowCells.Num() + PendingNewCellKeys.Num() >= FMath::Max(1, MaxCells)
					|| PendingNewCellKeys.Num() >= FMath::Max(1, MaxNewCellsPerStep)))
			{
				continue;
			}

			TotalWeight += FMath::Max(0.0f, Neighbor.TransferWeight);
		}

		if (TotalWeight <= KINDA_SMALL_NUMBER)
		{
			continue;
		}

		float AmountTransferredFromCell = 0.0f;
		FVector WeightedOutgoingDirection = FVector::ZeroVector;
		for (const FVeilstoneSurfaceFlowNeighbor& Neighbor : Neighbors)
		{
			const bool bNeedsNewCell =
				!CellIndexByKey.Contains(Neighbor.Key)
				&& !PendingNewCellKeys.Contains(Neighbor.Key);
			if (bNeedsNewCell
				&& (FlowCells.Num() + PendingNewCellKeys.Num() >= FMath::Max(1, MaxCells)
					|| PendingNewCellKeys.Num() >= FMath::Max(1, MaxNewCellsPerStep)))
			{
				continue;
			}

			const float TransferAmount =
				TransferBudget * FMath::Max(0.0f, Neighbor.TransferWeight) / TotalWeight;
			if (TransferAmount < SafeMinimumTransferAmount)
			{
				continue;
			}

			if (bNeedsNewCell)
			{
				PendingNewCellKeys.Add(Neighbor.Key);
			}

			FPendingFlowTransfer& PendingTransfer = PendingTransfers.FindOrAdd(Neighbor.Key);
			PendingTransfer.WorldPosition = Neighbor.WorldPosition;
			PendingTransfer.SurfaceNormal = Neighbor.SurfaceNormal;
			PendingTransfer.MaterialAmount += TransferAmount;
			PendingTransfer.WeightedDirection += Neighbor.TransferDirection * TransferAmount;
			PendingTransfer.bFallingTransition |= Neighbor.bFallingTransition;
			if (Neighbor.bFallingTransition)
			{
				PendingTransfer.TransitionStartPosition = Neighbor.TransitionStartPosition;
			}
			AmountTransferredFromCell += TransferAmount;
			WeightedOutgoingDirection += Neighbor.TransferDirection * TransferAmount;
		}

		if (AmountTransferredFromCell > 0.0f)
		{
			Cell.MaterialAmount = FMath::Max(0.0f, Cell.MaterialAmount - AmountTransferredFromCell);
			Cell.FlowDirection = WeightedOutgoingDirection.GetSafeNormal();
			bTransferredAnyMaterial = true;
		}
	}

	TArray<FIntVector> PendingKeys;
	PendingTransfers.GetKeys(PendingKeys);
	PendingKeys.Sort([](const FIntVector& Left, const FIntVector& Right)
	{
		return IsKeyBefore(Left, Right);
	});

	for (const FIntVector& PendingKey : PendingKeys)
	{
		const FPendingFlowTransfer& PendingTransfer = PendingTransfers.FindChecked(PendingKey);
		int32 CellIndex = INDEX_NONE;
		if (const int32* ExistingCellIndex = CellIndexByKey.Find(PendingKey))
		{
			CellIndex = *ExistingCellIndex;
			FVeilstoneSurfaceFlowCell& ExistingCell = FlowCells[CellIndex];
			if (FVector::DotProduct(ExistingCell.SurfaceNormal, PendingTransfer.SurfaceNormal) < 0.75f
				&& PendingTransfer.SurfaceNormal.Z > ExistingCell.SurfaceNormal.Z)
			{
				ExistingCell.WorldPosition = PendingTransfer.WorldPosition;
				ExistingCell.SurfaceNormal = PendingTransfer.SurfaceNormal;
			}
		}
		else
		{
			CellIndex = FindOrAddCell(
				PendingTransfer.WorldPosition,
				PendingTransfer.SurfaceNormal,
				PendingTransfer.bFallingTransition);
		}

		if (CellIndex == INDEX_NONE)
		{
			continue;
		}

		FVeilstoneSurfaceFlowCell& DestinationCell = FlowCells[CellIndex];
		DestinationCell.MaterialAmount += PendingTransfer.MaterialAmount;
		DestinationCell.FlowDirection = PendingTransfer.WeightedDirection.GetSafeNormal();
		DestinationCell.bFallingTransition |= PendingTransfer.bFallingTransition;
		if (PendingTransfer.bFallingTransition)
		{
			DestinationCell.TransitionStartPosition = PendingTransfer.TransitionStartPosition;
		}
	}

	for (FVeilstoneSurfaceFlowCell& Cell : FlowCells)
	{
		if (Cell.MaterialAmount >= FMath::Max(0.0f, MinimumFlowAmount))
		{
			Cell.SimulationAge += FMath::Max(0.0f, StepDuration);
		}
	}

	return bTransferredAnyMaterial;
}

void UVeilstoneSurfaceFlowComponent::DiscoverNeighbors(
	const FVeilstoneSurfaceFlowCell& Cell,
	TArray<FVeilstoneSurfaceFlowNeighbor>& OutNeighbors) const
{
	OutNeighbors.Reset();
	TArray<FVeilstoneSurfaceFlowDirection> FlowDirections;
	BuildFlowDirections(Cell, FlowDirections);
	TSet<FIntVector> AddedKeys;
	for (const FVeilstoneSurfaceFlowDirection& FlowDirection : FlowDirections)
	{
		FVeilstoneSurfaceFlowNeighbor Neighbor;
		if (ResolveNeighbor(Cell, FlowDirection, Neighbor)
			&& Neighbor.Key != Cell.Key
			&& !AddedKeys.Contains(Neighbor.Key))
		{
			AddedKeys.Add(Neighbor.Key);
			OutNeighbors.Add(Neighbor);
		}
	}
}

void UVeilstoneSurfaceFlowComponent::BuildFlowDirections(
	const FVeilstoneSurfaceFlowCell& Cell,
	TArray<FVeilstoneSurfaceFlowDirection>& OutDirections) const
{
	OutDirections.Reset();
	const FVector SafeNormal = Cell.SurfaceNormal.GetSafeNormal();
	if (SafeNormal.IsNearlyZero())
	{
		return;
	}

	const FVector WorldGravity = GetWorldGravity();
	const FVector GravityDirection = WorldGravity.GetSafeNormal();
	if (!GravityDirection.IsNearlyZero()
		&& FVector::DotProduct(SafeNormal, GravityDirection) > 0.75f)
	{
		OutDirections.Add({GravityDirection, FMath::Max(1.0f, DownhillFlowBias), true});
		return;
	}

	const FVector GravityAlongSurface = FVector::VectorPlaneProject(WorldGravity, SafeNormal);
	const float GravityStrength = WorldGravity.Size() > KINDA_SMALL_NUMBER
		? FMath::Clamp(GravityAlongSurface.Size() / WorldGravity.Size(), 0.0f, 1.0f)
		: 0.0f;
	if (GravityStrength > 0.01f)
	{
		const FVector DownhillDirection = GravityAlongSurface.GetSafeNormal();
		const FVector SidewaysDirection = FVector::CrossProduct(SafeNormal, DownhillDirection).GetSafeNormal();
		OutDirections.Add({
			DownhillDirection,
			FMath::Max(0.0f, SidewaysFlowWeight) + FMath::Max(0.0f, DownhillFlowBias) * GravityStrength});
		if (!SidewaysDirection.IsNearlyZero() && SidewaysFlowWeight > 0.0f)
		{
			OutDirections.Add({SidewaysDirection, SidewaysFlowWeight});
			OutDirections.Add({-SidewaysDirection, SidewaysFlowWeight});
		}
		return;
	}

	FVector TangentX;
	FVector TangentY;
	BuildStableSurfaceBasis(SafeNormal, TangentX, TangentY);
	if (TangentX.IsNearlyZero() || TangentY.IsNearlyZero())
	{
		return;
	}

	OutDirections.Add({TangentX, 1.0f});
	OutDirections.Add({-TangentX, 1.0f});
	OutDirections.Add({TangentY, 1.0f});
	OutDirections.Add({-TangentY, 1.0f});
}

bool UVeilstoneSurfaceFlowComponent::ResolveNeighbor(
	const FVeilstoneSurfaceFlowCell& Cell,
	const FVeilstoneSurfaceFlowDirection& FlowDirection,
	FVeilstoneSurfaceFlowNeighbor& OutNeighbor) const
{
	const float SafeGridSize = FMath::Max(10.0f, GridSize);
	if (FlowDirection.bGravityRelease)
	{
		const FVector GravityDirection = GetWorldGravity().GetSafeNormal();
		if (GravityDirection.IsNearlyZero() || MaximumDropSearchDistance <= 0.0f)
		{
			return false;
		}

		FHitResult LandingHit;
		const FVector FallStart = Cell.WorldPosition + GravityDirection * FMath::Max(0.0f, SurfaceOffset);
		const FVector FallEnd = FallStart + GravityDirection * FMath::Max(0.0f, MaximumDropSearchDistance);
		if (!TraceSupportSurface(FallStart, FallEnd, LandingHit)
			|| FVector::DotProduct(LandingHit.ImpactNormal.GetSafeNormal(), -GravityDirection) < 0.2f)
		{
			return false;
		}

		const FVector LandingNormal = LandingHit.ImpactNormal.GetSafeNormal();
		const FVector LandingPosition = LandingHit.ImpactPoint + LandingNormal * FMath::Max(0.0f, SurfaceOffset);
		if (LandingNormal.IsNearlyZero() || LandingNormal.ContainsNaN() || LandingPosition.ContainsNaN())
		{
			return false;
		}

		const float MaximumDistance = FMath::Max(0.0f, MaximumSimulationDistanceFromSource);
		if (MaximumDistance > 0.0f
			&& FVector::DistSquared(LandingPosition, SourceWorldPosition) > FMath::Square(MaximumDistance))
		{
			return false;
		}

		OutNeighbor.Key = MakeCellKey(LandingPosition);
		OutNeighbor.WorldPosition = LandingPosition;
		OutNeighbor.SurfaceNormal = LandingNormal;
		OutNeighbor.TransferDirection = (LandingPosition - Cell.WorldPosition).GetSafeNormal();
		OutNeighbor.TransferWeight = FMath::Max(0.0f, FlowDirection.Weight);
		OutNeighbor.bFallingTransition = true;
		OutNeighbor.TransitionStartPosition = Cell.WorldPosition;
		return !OutNeighbor.TransferDirection.IsNearlyZero();
	}

	const FVector CandidateDirection =
		FVector::VectorPlaneProject(FlowDirection.Direction, Cell.SurfaceNormal).GetSafeNormal();
	if (CandidateDirection.IsNearlyZero())
	{
		return false;
	}

	const FVector CandidatePosition = Cell.WorldPosition + CandidateDirection * SafeGridSize;
	const float PathOffset = FMath::Max(4.0f, SurfaceOffset + 2.0f);
	FHitResult PathHit;
	const bool bHasEarlyPathHit = TraceSupportSurface(
		Cell.WorldPosition + Cell.SurfaceNormal * PathOffset,
		CandidatePosition + Cell.SurfaceNormal * PathOffset,
		PathHit)
		&& PathHit.Distance < SafeGridSize * 0.8f;
	const FVector GravityDirection = GetWorldGravity().GetSafeNormal();
	const bool bPathHitIsDownwardSurfaceTransition = bHasEarlyPathHit
		&& !GravityDirection.IsNearlyZero()
		&& FVector::DotProduct(CandidateDirection, GravityDirection) > 0.5f
		&& FVector::DotProduct(PathHit.ImpactNormal.GetSafeNormal(), -GravityDirection) >= 0.2f;
	if (bHasEarlyPathHit && !bPathHitIsDownwardSurfaceTransition)
	{
		return false;
	}

	FHitResult SupportHit;
	bool bFallingTransition = false;
	if (bPathHitIsDownwardSurfaceTransition)
	{
		const FVector LandingNormal = PathHit.ImpactNormal.GetSafeNormal();
		const FVector TransitionCandidate =
			PathHit.ImpactPoint
			+ Cell.SurfaceNormal.GetSafeNormal() * SafeGridSize
			+ LandingNormal * FMath::Max(0.0f, SurfaceOffset);
		if (!FindSupportAlongNormal(TransitionCandidate, LandingNormal, SurfaceProbeDepth, SupportHit))
		{
			return false;
		}
	}
	else if (!FindSupportAlongNormal(CandidatePosition, Cell.SurfaceNormal, SurfaceProbeDepth, SupportHit))
	{
		if (GravityDirection.IsNearlyZero() || MaximumDropSearchDistance <= 0.0f)
		{
			return false;
		}

		const FVector FallTraceStart = CandidatePosition - GravityDirection * FMath::Max(0.0f, MaximumStepUpHeight);
		const FVector FallTraceEnd =
			FallTraceStart + GravityDirection * FMath::Max(0.0f, MaximumDropSearchDistance);
		if (!TraceSupportSurface(FallTraceStart, FallTraceEnd, SupportHit)
			|| FVector::DotProduct(SupportHit.ImpactNormal.GetSafeNormal(), -GravityDirection) < 0.2f)
		{
			return false;
		}

		bFallingTransition = true;
	}

	const FVector SupportedNormal = SupportHit.ImpactNormal.GetSafeNormal();
	if (SupportedNormal.IsNearlyZero() || SupportedNormal.ContainsNaN())
	{
		return false;
	}

	const FVector SupportedPosition = SupportHit.ImpactPoint + SupportedNormal * FMath::Max(0.0f, SurfaceOffset);
	if (SupportedPosition.ContainsNaN())
	{
		return false;
	}
	const FVector WorldGravity = GetWorldGravity();
	if (!GravityDirection.IsNearlyZero())
	{
		const float UpwardDistance = FVector::DotProduct(SupportedPosition - Cell.WorldPosition, -GravityDirection);
		if (UpwardDistance > FMath::Max(0.0f, MaximumStepUpHeight))
		{
			return false;
		}

		const FVector GravityAlongSurface = FVector::VectorPlaneProject(WorldGravity, Cell.SurfaceNormal);
		const FVector ActualTransferDirection = (SupportedPosition - Cell.WorldPosition).GetSafeNormal();
		if (GravityAlongSurface.Size() > WorldGravity.Size() * 0.01f
			&& FVector::DotProduct(ActualTransferDirection, GravityAlongSurface.GetSafeNormal()) < -0.05f)
		{
			return false;
		}
	}

	const float MaximumDistance = FMath::Max(0.0f, MaximumSimulationDistanceFromSource);
	if (MaximumDistance > 0.0f
		&& FVector::DistSquared(SupportedPosition, SourceWorldPosition) > FMath::Square(MaximumDistance))
	{
		return false;
	}

	OutNeighbor.Key = MakeCellKey(SupportedPosition);
	OutNeighbor.WorldPosition = SupportedPosition;
	OutNeighbor.SurfaceNormal = SupportedNormal;
	OutNeighbor.TransferDirection = (SupportedPosition - Cell.WorldPosition).GetSafeNormal();
	OutNeighbor.TransferWeight = FMath::Max(0.0f, FlowDirection.Weight);
	OutNeighbor.bFallingTransition = bFallingTransition;
	OutNeighbor.TransitionStartPosition = bFallingTransition ? Cell.WorldPosition : FVector::ZeroVector;
	return !OutNeighbor.TransferDirection.IsNearlyZero();
}

bool UVeilstoneSurfaceFlowComponent::TraceSupportSurface(
	const FVector& TraceStart,
	const FVector& TraceEnd,
	FHitResult& OutHit) const
{
	UWorld* World = GetWorld();
	if (!World || TraceStart.ContainsNaN() || TraceEnd.ContainsNaN())
	{
		return false;
	}

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(VeilstoneSurfaceFlow), false, GetOwner());
	QueryParams.AddIgnoredActor(GetOwner());
	if (AActor* IgnoredSourceActor = SourceActorToIgnore.Get())
	{
		QueryParams.AddIgnoredActor(IgnoredSourceActor);
	}

	TArray<FHitResult> Hits;
	FCollisionObjectQueryParams ObjectQueryParams;
	ObjectQueryParams.AddObjectTypesToQuery(ECC_WorldStatic);
	ObjectQueryParams.AddObjectTypesToQuery(ECC_WorldDynamic);
	World->LineTraceMultiByObjectType(
		Hits,
		TraceStart,
		TraceEnd,
		ObjectQueryParams,
		QueryParams);

	for (const FHitResult& Hit : Hits)
	{
		UPrimitiveComponent* HitComponent = Hit.GetComponent();
		AActor* HitActor = Hit.GetActor();
		if (!IsValid(HitComponent)
			|| !IsValid(HitActor)
			|| HitActor->IsA<APawn>()
			|| HitComponent->IsSimulatingPhysics())
		{
			continue;
		}

		const bool bStaticWorldObject = HitComponent->GetCollisionObjectType() == ECC_WorldStatic;
		const bool bNonSimulatingStaticMeshActor = HitActor->IsA<AStaticMeshActor>();
		if (bStaticWorldObject || bNonSimulatingStaticMeshActor)
		{
			OutHit = Hit;
			return true;
		}
	}

	return false;
}

bool UVeilstoneSurfaceFlowComponent::FindSourceSupportBelow(const FVector& Origin, FHitResult& OutHit) const
{
	return FindInitialSourceSupport(Origin, FVector::UpVector, MaximumDropSearchDistance, OutHit)
		&& !OutHit.bStartPenetrating && OutHit.ImpactNormal.Z > KINDA_SMALL_NUMBER;
}

bool UVeilstoneSurfaceFlowComponent::FindInitialSourceSupport(
	const FVector& CandidatePosition,
	const FVector& PreferredNormal,
	const float ProbeDepth,
	FHitResult& OutHit) const
{
	const FVector SafeNormal = PreferredNormal.GetSafeNormal();
	if (SafeNormal.IsNearlyZero() || CandidatePosition.ContainsNaN())
	{
		return false;
	}

	const FVector TraceStart =
		CandidatePosition + SafeNormal * FMath::Max(0.0f, SourceSurfaceProbeOffset);
	const FVector TraceEnd = CandidatePosition - SafeNormal * FMath::Max(0.0f, ProbeDepth);
	const bool bHitSupport = TraceSupportSurface(TraceStart, TraceEnd, OutHit);
	if (bDebugDrawFlow && GetWorld())
	{
		DrawDebugDirectionalArrow(
			GetWorld(),
			CandidatePosition,
			CandidatePosition + SafeNormal * 40.0f,
			10.0f,
			FColor::Cyan,
			false,
			5.0f,
			0,
			1.5f);
		DrawDebugLine(
			GetWorld(),
			TraceStart,
			TraceEnd,
			bHitSupport ? FColor::Green : FColor::Red,
			false,
			5.0f,
			0,
			1.5f);
		if (bHitSupport)
		{
			DrawDebugPoint(GetWorld(), OutHit.ImpactPoint, 12.0f, FColor::Yellow, false, 5.0f);
		}
	}

	return bHitSupport;
}

bool UVeilstoneSurfaceFlowComponent::FindSupportAlongNormal(
	const FVector& CandidatePosition,
	const FVector& PreferredNormal,
	const float ProbeDepth,
	FHitResult& OutHit) const
{
	const FVector SafeNormal = PreferredNormal.GetSafeNormal();
	if (SafeNormal.IsNearlyZero())
	{
		return false;
	}

	const FVector TraceStart = CandidatePosition + SafeNormal * FMath::Max(0.0f, SurfaceProbeHeight);
	const FVector TraceEnd = CandidatePosition - SafeNormal * FMath::Max(0.0f, ProbeDepth);
	return TraceSupportSurface(TraceStart, TraceEnd, OutHit);
}

int32 UVeilstoneSurfaceFlowComponent::FindOrAddCell(
	const FVector& WorldPosition,
	const FVector& WorldSurfaceNormal,
	const bool bFallingTransition)
{
	const FVector SafeSurfaceNormal = WorldSurfaceNormal.GetSafeNormal();
	if (WorldPosition.ContainsNaN() || SafeSurfaceNormal.IsNearlyZero() || SafeSurfaceNormal.ContainsNaN())
	{
		return INDEX_NONE;
	}

	const FIntVector CellKey = MakeCellKey(WorldPosition);
	if (const int32* ExistingCellIndex = CellIndexByKey.Find(CellKey))
	{
		return *ExistingCellIndex;
	}

	if (FlowCells.Num() >= FMath::Max(1, MaxCells))
	{
		return INDEX_NONE;
	}

	const float MaximumDistance = FMath::Max(0.0f, MaximumSimulationDistanceFromSource);
	if (MaximumDistance > 0.0f
		&& FVector::DistSquared(WorldPosition, SourceWorldPosition) > FMath::Square(MaximumDistance))
	{
		return INDEX_NONE;
	}

	FVeilstoneSurfaceFlowCell& NewCell = FlowCells.AddDefaulted_GetRef();
	NewCell.Id = NextCellId++;
	NewCell.Key = CellKey;
	NewCell.WorldPosition = WorldPosition;
	NewCell.SurfaceNormal = SafeSurfaceNormal;
	NewCell.bFallingTransition = bFallingTransition;
	const int32 NewCellIndex = FlowCells.Num() - 1;
	CellIndexByKey.Add(CellKey, NewCellIndex);
	return NewCellIndex;
}

FIntVector UVeilstoneSurfaceFlowComponent::MakeCellKey(const FVector& WorldPosition) const
{
	const float SafeGridSize = FMath::Max(10.0f, GridSize);
	return FIntVector(
		FMath::RoundToInt(WorldPosition.X / SafeGridSize),
		FMath::RoundToInt(WorldPosition.Y / SafeGridSize),
		FMath::RoundToInt(WorldPosition.Z / SafeGridSize));
}

void UVeilstoneSurfaceFlowComponent::DrawFlowDebug() const
{
#if ENABLE_DRAW_DEBUG
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const float SafeGridSize = FMath::Max(10.0f, GridSize);
	const float DebugDuration = FMath::Max(0.02f, SimulationInterval * 1.25f);
	for (const FVeilstoneSurfaceFlowCell& Cell : FlowCells)
	{
		if (Cell.MaterialAmount < FMath::Max(0.0f, MinimumFlowAmount))
		{
			continue;
		}

		const float FillAlpha = FMath::Clamp(Cell.MaterialAmount, 0.0f, 1.0f);
		const FColor CellColor = FLinearColor::LerpUsingHSV(
			FLinearColor(0.05f, 0.2f, 1.0f),
			FLinearColor(1.0f, 0.15f, 0.0f),
			FillAlpha).ToFColor(true);
		DrawDebugPoint(
			World,
			Cell.WorldPosition,
			Cell.bFallingTransition ? 12.0f : 7.0f,
			Cell.bFallingTransition ? FColor::Magenta : CellColor,
			false,
			DebugDuration);
		FVector TangentX;
		FVector TangentY;
		BuildStableSurfaceBasis(Cell.SurfaceNormal, TangentX, TangentY);
		const FQuat CellRotation = FRotationMatrix::MakeFromXZ(TangentX, Cell.SurfaceNormal).ToQuat();
		DrawDebugBox(
			World,
			Cell.WorldPosition,
			FVector(SafeGridSize * 0.45f, SafeGridSize * 0.45f, 1.5f),
			CellRotation,
			CellColor,
			false,
			DebugDuration,
			0,
			1.0f);
		DrawDebugDirectionalArrow(
			World,
			Cell.WorldPosition,
			Cell.WorldPosition + Cell.SurfaceNormal * 20.0f,
			6.0f,
			FColor::Green,
			false,
			DebugDuration,
			0,
			1.0f);
		if (!Cell.FlowDirection.IsNearlyZero())
		{
			DrawDebugDirectionalArrow(
				World,
				Cell.WorldPosition + Cell.SurfaceNormal * 3.0f,
				Cell.WorldPosition + Cell.SurfaceNormal * 3.0f + Cell.FlowDirection * 25.0f,
				6.0f,
				FColor::Cyan,
				false,
				DebugDuration,
				0,
				1.5f);
		}
	}
#endif
}

FVector UVeilstoneSurfaceFlowComponent::GetWorldGravity() const
{
	const UWorld* World = GetWorld();
	const float GravityZ = World ? World->GetGravityZ() : -980.0f;
	return FVector(0.0f, 0.0f, GravityZ);
}

void UVeilstoneSurfaceFlowComponent::NotifyFlowUpdated()
{
	++FlowRevision;
	FlowUpdatedDelegate.Broadcast();
}
