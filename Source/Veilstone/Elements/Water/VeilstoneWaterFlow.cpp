// Copyright Epic Games, Inc. All Rights Reserved.

#include "Elements/Water/VeilstoneWaterFlow.h"

#include "CollisionQueryParams.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Elements/Fire/VeilstoneFireVolume.h"
#include "Elements/Flow/VeilstoneElementFlowSubsystem.h"
#include "Elements/Flow/VeilstoneSurfaceFlowComponent.h"
#include "Elements/Flow/VeilstoneSurfaceFlowTypes.h"
#include "Elements/Magma/VeilstoneMagmaFlow.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/RotationMatrix.h"

namespace
{
constexpr float FiniteWaterRetentionDuration = 4.0f;

struct FWaterForceAccumulator
{
	FVector WeightedDirection = FVector::ZeroVector;
	float DirectionalWeight = 0.0f;
	float WeightedFill = 0.0f;
	float ProximityWeight = 0.0f;
	float WeightedSourceMultiplier = 0.0f;
};

void AddWaterForceSample(
	FWaterForceAccumulator& Accumulator,
	const FVector& Direction,
	const float FillAlpha,
	const float ProximityWeight,
	const float SourceMultiplier)
{
	const FVector SafeDirection = Direction.GetSafeNormal();
	const float SafeFill = FMath::Clamp(FillAlpha, 0.0f, 1.0f);
	const float SafeProximity = FMath::Clamp(ProximityWeight, 0.05f, 1.0f);
	const float SampleWeight = SafeFill * SafeProximity;
	if (SafeDirection.IsNearlyZero() || SampleWeight <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	Accumulator.WeightedDirection += SafeDirection * SampleWeight;
	Accumulator.DirectionalWeight += SampleWeight;
	Accumulator.WeightedFill += SafeFill * SafeProximity;
	Accumulator.ProximityWeight += SafeProximity;
	Accumulator.WeightedSourceMultiplier += FMath::Max(1.0f, SourceMultiplier) * SampleWeight;
}

bool ResolveWaterForce(
	const FWaterForceAccumulator& Accumulator,
	const float BaseForce,
	const float MaximumForce,
	FVector& OutForce)
{
	OutForce = FVector::ZeroVector;
	if (Accumulator.DirectionalWeight <= KINDA_SMALL_NUMBER
		|| Accumulator.ProximityWeight <= KINDA_SMALL_NUMBER)
	{
		return false;
	}

	const float DirectionMagnitude = Accumulator.WeightedDirection.Size();
	if (DirectionMagnitude <= KINDA_SMALL_NUMBER)
	{
		return false;
	}

	const float DirectionCoherence = FMath::Clamp(
		DirectionMagnitude / Accumulator.DirectionalWeight,
		0.0f,
		1.0f);
	const float AverageFill = FMath::Clamp(
		Accumulator.WeightedFill / Accumulator.ProximityWeight,
		0.0f,
		1.0f);
	const float AverageSourceMultiplier = FMath::Max(
		1.0f,
		Accumulator.WeightedSourceMultiplier / Accumulator.DirectionalWeight);
	const float ForceMagnitude = FMath::Min(
		FMath::Max(0.0f, MaximumForce),
		FMath::Max(0.0f, BaseForce) * AverageFill * DirectionCoherence * AverageSourceMultiplier);
	if (ForceMagnitude <= KINDA_SMALL_NUMBER)
	{
		return false;
	}

	OutForce = Accumulator.WeightedDirection.GetSafeNormal() * ForceMagnitude;
	return !OutForce.ContainsNaN();
}
}

AVeilstoneWaterFlow::AVeilstoneWaterFlow()
{
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(SceneRoot);

	SurfaceFlowComponent = CreateDefaultSubobject<UVeilstoneSurfaceFlowComponent>(TEXT("SurfaceFlowComponent"));
	FVeilstoneSurfaceFlowTuning WaterTuning;
	WaterTuning.GridSize = 50.0f;
	WaterTuning.SimulationInterval = 0.075f;
	WaterTuning.SourceInjectionRate = 18.0f;
	WaterTuning.TransferFractionPerStep = 0.75f;
	WaterTuning.RetainedMaterialAmount = 0.01f;
	WaterTuning.MinimumFlowAmount = 0.01f;
	WaterTuning.MinimumTransferAmount = 0.001f;
	WaterTuning.PostSourceSettlingDuration = 1.0f;
	WaterTuning.DownhillFlowBias = 8.0f;
	WaterTuning.SidewaysFlowWeight = 0.35f;
	WaterTuning.MaximumDropSearchDistance = 1000.0f;
	WaterTuning.MaxCells = 250;
	WaterTuning.MaxNewCellsPerStep = 20;
	WaterTuning.MaximumSimulationDistanceFromSource = 3500.0f;
	SurfaceFlowComponent->ApplyTuningProfile(WaterTuning);

	WaterSurfaceInstances = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("WaterSurfaceInstances"));
	WaterSurfaceInstances->SetupAttachment(SceneRoot);
	WaterSurfaceInstances->SetMobility(EComponentMobility::Movable);
	WaterSurfaceInstances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WaterSurfaceInstances->SetGenerateOverlapEvents(false);
	WaterSurfaceInstances->SetCanEverAffectNavigation(false);
	WaterSurfaceInstances->SetCastShadow(false);
	WaterSurfaceInstances->SetNumCustomDataFloats(1);

	WaterFallInstances = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("WaterFallInstances"));
	WaterFallInstances->SetupAttachment(SceneRoot);
	WaterFallInstances->SetMobility(EComponentMobility::Movable);
	WaterFallInstances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WaterFallInstances->SetGenerateOverlapEvents(false);
	WaterFallInstances->SetCanEverAffectNavigation(false);
	WaterFallInstances->SetCastShadow(false);
	WaterFallInstances->SetNumCustomDataFloats(1);
}

void AVeilstoneWaterFlow::BeginPlay()
{
	Super::BeginPlay();

	SurfaceFlowComponent->OnFlowUpdated().AddUObject(this, &AVeilstoneWaterFlow::HandleFlowUpdated);
	InitializeVisualMaterial();
	if (bAutoStartForTesting)
	{
		StartFlowForTesting();
	}
}

void AVeilstoneWaterFlow::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(RetentionTimerHandle);
	GetWorldTimerManager().ClearTimer(ForceTimerHandle);
	GetWorldTimerManager().ClearTimer(DrainTimerHandle);
	UnregisterActiveFlow();
	if (SurfaceFlowComponent)
	{
		SurfaceFlowComponent->OnFlowUpdated().RemoveAll(this);
	}

	Super::EndPlay(EndPlayReason);
}

void AVeilstoneWaterFlow::InitializeFromPortalTarget(
	const FVeilstonePortalTarget& Target,
	const float PortalWidth,
	const float PortalHeight)
{
	if (!Target.bIsValid
		|| PortalWidth <= 0.0f
		|| PortalHeight <= 0.0f
		|| bHasStarted
		|| bIsDraining
		|| bHasStopped)
	{
		Destroy();
		return;
	}

	SetActorLocationAndRotation(Target.Location, Target.Rotation);
	SourceDirection = Target.SurfaceNormal.GetSafeNormal();
	if (SourceDirection.IsNearlyZero()
		|| !SurfaceFlowComponent->InitializeSourceArea(
			Target.Location,
			Target.SurfaceNormal,
			Target.Rotation.RotateVector(FVector::RightVector),
			Target.Rotation.RotateVector(FVector::UpVector),
			PortalWidth,
			PortalHeight,
			this))
	{
		Destroy();
		return;
	}

	StartInitializedFlow();
}

void AVeilstoneWaterFlow::InitializeFromReactionSource(
	const FVector& Origin, float Width, float Height, double VolumeCm3)
{
	if (bHasStarted || bIsDraining || bHasStopped)
	{
		return;
	}

	FHitResult Support;
	if (!FMath::IsFinite(VolumeCm3) || VolumeCm3 <= 0.0
		|| !FMath::IsFinite(Width) || Width <= 0.0f || !FMath::IsFinite(Height) || Height <= 0.0f
		|| !SurfaceFlowComponent->FindSourceSupportBelow(Origin, Support))
	{
		Destroy();
		return;
	}

	SourceDirection = Support.ImpactNormal.GetSafeNormal();
	const FMatrix Basis = FRotationMatrix::MakeFromX(SourceDirection);
	SetActorLocationAndRotation(Support.ImpactPoint, Basis.Rotator());
	if (!SurfaceFlowComponent->InitializeSourceArea(Support.ImpactPoint, SourceDirection,
		Basis.GetUnitAxis(EAxis::Y), Basis.GetUnitAxis(EAxis::Z), Width, Height, this, VolumeCm3))
	{
		Destroy();
		return;
	}

	StartInitializedFlow();
}

void AVeilstoneWaterFlow::OnPortalClosed()
{
	if (!GetWorldTimerManager().IsTimerActive(RetentionTimerHandle))
	{
		BeginDrain();
	}
}

void AVeilstoneWaterFlow::BeginFiniteRetention()
{
	SurfaceFlowComponent->RetainFiniteMaterial();
	GetWorldTimerManager().SetTimer(RetentionTimerHandle, this,
		&AVeilstoneWaterFlow::BeginDrain, FiniteWaterRetentionDuration, false);
}

void AVeilstoneWaterFlow::BeginDrain()
{
	if (!bHasStarted || bIsDraining || bHasStopped)
	{
		return;
	}

	SurfaceFlowComponent->StopSource();
	bIsDraining = true;
	DrainElapsed = 0.0f;
	OnWaterDraining();
	if (!IsValid(this))
	{
		return;
	}

	if (PostSourceDrainDuration <= 0.0f)
	{
		FinishDrain();
		return;
	}

	GetWorldTimerManager().SetTimer(
		DrainTimerHandle,
		this,
		&AVeilstoneWaterFlow::UpdateDrain,
		FMath::Max(0.02f, DrainUpdateInterval),
		true);
}

bool AVeilstoneWaterFlow::StartFlowForTesting()
{
	if (bHasStarted || bIsDraining || bHasStopped || !SurfaceFlowComponent)
	{
		return false;
	}

	SourceDirection = GetActorUpVector().GetSafeNormal();
	if (SourceDirection.IsNearlyZero()
		|| !SurfaceFlowComponent->InitializeSource(
			GetActorLocation(),
			SourceDirection,
			TestSourceWidth,
			this))
	{
		return false;
	}

	StartInitializedFlow();
	return true;
}

void AVeilstoneWaterFlow::StopFlowForTesting()
{
	OnPortalClosed();
}

void AVeilstoneWaterFlow::StartInitializedFlow()
{
	if (bHasStarted || !SurfaceFlowComponent)
	{
		return;
	}

	bHasStarted = true;
	DrainElapsed = 0.0f;
	UpdateMaterialParameters(0.0f);
	SurfaceFlowComponent->StartSource();
	RegisterActiveFlow();
	StartForceTimer();
	// Small budgets can be placed entirely during source initialization.
	if (SurfaceFlowComponent->IsFiniteSourceExhausted())
	{
		BeginFiniteRetention();
	}
	RebuildVisualInstances(true);
	OnWaterStarted();
}

void AVeilstoneWaterFlow::InitializeVisualMaterial()
{
	if (WaterMaterialInstance)
	{
		return;
	}

	UMaterialInterface* MaterialTemplate = WaterMaterial;
	if (!MaterialTemplate && WaterSurfaceInstances)
	{
		MaterialTemplate = WaterSurfaceInstances->GetMaterial(0);
	}
	if (!MaterialTemplate)
	{
		return;
	}

	WaterMaterialInstance = UMaterialInstanceDynamic::Create(MaterialTemplate, this);
	WaterSurfaceInstances->SetMaterial(0, WaterMaterialInstance);
	WaterFallInstances->SetMaterial(0, WaterMaterialInstance);
	UpdateMaterialParameters(bIsDraining ? 1.0f - GetDrainStrength() : 0.0f);
}

void AVeilstoneWaterFlow::HandleFlowUpdated()
{
	if (bHasStarted && !bIsDraining && !bHasStopped && SurfaceFlowComponent->IsSourceActive()
		&& SurfaceFlowComponent->IsFiniteSourceExhausted())
	{
		BeginFiniteRetention();
	}
	RebuildVisualInstances();
}

void AVeilstoneWaterFlow::RebuildVisualInstances(const bool bForceUpdate)
{
	if (!SurfaceFlowComponent || !WaterSurfaceInstances || !WaterFallInstances)
	{
		return;
	}

	const uint32 FlowRevision = SurfaceFlowComponent->GetFlowRevision();
	if (!bForceUpdate && FlowRevision == LastRenderedFlowRevision)
	{
		return;
	}

	LastRenderedFlowRevision = FlowRevision;
	WaterSurfaceInstances->ClearInstances();
	WaterFallInstances->ClearInstances();

	TArray<FVeilstoneSurfaceFlowCell> ActiveCells;
	SurfaceFlowComponent->GetActiveFlowCells(ActiveCells);
	TArray<FTransform> SurfaceTransforms;
	TArray<FTransform> FallTransforms;
	TArray<float> SurfaceFillValues;
	TArray<float> FallFillValues;
	SurfaceTransforms.Reserve(ActiveCells.Num());
	FallTransforms.Reserve(ActiveCells.Num());
	SurfaceFillValues.Reserve(ActiveCells.Num());
	FallFillValues.Reserve(ActiveCells.Num());
	const float GridSize = SurfaceFlowComponent->GetGridSize();
	const float DrainStrength = GetDrainStrength();
	for (const FVeilstoneSurfaceFlowCell& Cell : ActiveCells)
	{
		const float FillAlpha = FMath::Clamp(Cell.MaterialAmount * DrainStrength, 0.0f, 1.0f);
		if (FillAlpha <= KINDA_SMALL_NUMBER)
		{
			continue;
		}

		const float VisualFillAlpha = FMath::Sqrt(FillAlpha);
		if (Cell.bFallingTransition)
		{
			const FVector FallVector = Cell.WorldPosition - Cell.TransitionStartPosition;
			const float FallLength = FallVector.Size();
			if (FallLength > KINDA_SMALL_NUMBER && !FallVector.ContainsNaN())
			{
				const float FallRadius =
					GridSize * FMath::Max(0.05f, FallWidthFraction)
					* FMath::Lerp(0.45f, 1.0f, VisualFillAlpha);
				FallTransforms.Emplace(
					FRotationMatrix::MakeFromZ(FallVector.GetSafeNormal()).ToQuat(),
					(Cell.WorldPosition + Cell.TransitionStartPosition) * 0.5f,
					FVector(FallRadius * 2.0f, FallRadius * 2.0f, FallLength) / 100.0f);
				FallFillValues.Add(FillAlpha);
			}
			continue;
		}

		const FVector SafeNormal = Cell.SurfaceNormal.GetSafeNormal();
		if (SafeNormal.IsNearlyZero() || SafeNormal.ContainsNaN())
		{
			continue;
		}

		const float PatchThickness = FMath::Lerp(
			FMath::Max(0.1f, MinimumPatchThickness),
			FMath::Max(MinimumPatchThickness, MaximumPatchThickness),
			FillAlpha);
		const float CoverageScale = FMath::Lerp(
			FMath::Clamp(MinimumPatchCoverageScale, 0.1f, 1.0f),
			1.0f,
			VisualFillAlpha);
		const float PatchSize = GridSize * FMath::Max(1.0f, PatchOverlapScale) * CoverageScale;
		SurfaceTransforms.Emplace(
			FRotationMatrix::MakeFromZ(SafeNormal).ToQuat(),
			Cell.WorldPosition + SafeNormal * FMath::Max(0.0f, SurfaceVisualOffset),
			FVector(PatchSize, PatchSize, PatchThickness) / 100.0f);
		SurfaceFillValues.Add(FillAlpha);
	}

	if (!SurfaceTransforms.IsEmpty())
	{
		WaterSurfaceInstances->AddInstances(SurfaceTransforms, false, true, false);
		for (int32 InstanceIndex = 0; InstanceIndex < SurfaceFillValues.Num(); ++InstanceIndex)
		{
			WaterSurfaceInstances->SetCustomDataValue(
				InstanceIndex,
				0,
				SurfaceFillValues[InstanceIndex],
				InstanceIndex == SurfaceFillValues.Num() - 1);
		}
	}
	if (!FallTransforms.IsEmpty())
	{
		WaterFallInstances->AddInstances(FallTransforms, false, true, false);
		for (int32 InstanceIndex = 0; InstanceIndex < FallFillValues.Num(); ++InstanceIndex)
		{
			WaterFallInstances->SetCustomDataValue(
				InstanceIndex,
				0,
				FallFillValues[InstanceIndex],
				InstanceIndex == FallFillValues.Num() - 1);
		}
	}
}

void AVeilstoneWaterFlow::UpdateMaterialParameters(const float DrainAlpha)
{
	if (!WaterMaterialInstance)
	{
		InitializeVisualMaterial();
	}
	if (!WaterMaterialInstance)
	{
		return;
	}

	const float SafeDrainAlpha = FMath::Clamp(DrainAlpha, 0.0f, 1.0f);
	WaterMaterialInstance->SetVectorParameterValue(TEXT("WaterColor"), WaterColor);
	WaterMaterialInstance->SetVectorParameterValue(TEXT("DeepWaterColor"), DeepWaterColor);
	WaterMaterialInstance->SetScalarParameterValue(TEXT("WaterOpacity"), FMath::Clamp(WaterOpacity, 0.0f, 1.0f));
	WaterMaterialInstance->SetScalarParameterValue(TEXT("FlowSpeed"), FMath::Max(0.0f, FlowSpeed));
	WaterMaterialInstance->SetScalarParameterValue(TEXT("FillStrength"), FMath::Max(0.0f, FillStrength));
	WaterMaterialInstance->SetScalarParameterValue(TEXT("DrainAlpha"), SafeDrainAlpha);
}

void AVeilstoneWaterFlow::StartForceTimer()
{
	if (bHasStopped || ForceUpdateInterval <= 0.0f || GetWorldTimerManager().IsTimerActive(ForceTimerHandle))
	{
		return;
	}

	GetWorldTimerManager().SetTimer(
		ForceTimerHandle,
		this,
		&AVeilstoneWaterFlow::ApplyWaterForces,
		FMath::Max(0.02f, ForceUpdateInterval),
		true);
}

void AVeilstoneWaterFlow::ApplyWaterForces()
{
	UWorld* World = GetWorld();
	if (!World || bHasStopped || !SurfaceFlowComponent)
	{
		GetWorldTimerManager().ClearTimer(ForceTimerHandle);
		return;
	}

	const float DrainStrength = GetDrainStrength();
	if (DrainStrength <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	TArray<FVeilstoneSurfaceFlowCell> ActiveCells;
	SurfaceFlowComponent->GetActiveFlowCells(ActiveCells);
	if (ActiveCells.IsEmpty())
	{
		return;
	}

	TMap<TWeakObjectPtr<ACharacter>, FWaterForceAccumulator> CharacterForces;
	TMap<TWeakObjectPtr<UPrimitiveComponent>, FWaterForceAccumulator> PhysicsForces;
	FCollisionObjectQueryParams ObjectQueryParams;
	ObjectQueryParams.AddObjectTypesToQuery(ECC_Pawn);
	ObjectQueryParams.AddObjectTypesToQuery(ECC_PhysicsBody);
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(VeilstoneWaterForce), false, this);
	QueryParams.AddIgnoredActor(this);
	QueryParams.AddIgnoredActor(GetOwner());

	const float GridSize = SurfaceFlowComponent->GetGridSize();
	const int32 QueryCellCount = FMath::Min(ActiveCells.Num(), FMath::Max(1, MaxForceQueryCells));
	for (int32 QueryIndex = 0; QueryIndex < QueryCellCount; ++QueryIndex)
	{
		const int32 CellIndex = FMath::Min(
			ActiveCells.Num() - 1,
			FMath::FloorToInt(static_cast<float>(QueryIndex) * ActiveCells.Num() / QueryCellCount));
		const FVeilstoneSurfaceFlowCell& Cell = ActiveCells[CellIndex];
		const float FillAlpha = FMath::Clamp(Cell.MaterialAmount * DrainStrength, 0.0f, 1.0f);
		if (FillAlpha < FMath::Max(0.0f, MinimumFillForForce))
		{
			continue;
		}

		FVector QueryCenter;
		FQuat QueryRotation;
		FCollisionShape QueryShape;
		FVector FlowDirection = Cell.FlowDirection.GetSafeNormal();
		if (Cell.bFallingTransition)
		{
			const FVector FallVector = Cell.WorldPosition - Cell.TransitionStartPosition;
			const float FallLength = FallVector.Size();
			if (FallLength <= KINDA_SMALL_NUMBER || FallVector.ContainsNaN())
			{
				continue;
			}

			FlowDirection = FallVector.GetSafeNormal();
			QueryCenter = (Cell.WorldPosition + Cell.TransitionStartPosition) * 0.5f;
			QueryRotation = FRotationMatrix::MakeFromZ(FlowDirection).ToQuat();
			QueryShape = FCollisionShape::MakeBox(FVector(
				FMath::Max(1.0f, FallForceRadius),
				FMath::Max(1.0f, FallForceRadius),
				FallLength * 0.5f));
		}
		else
		{
			const FVector SurfaceNormal = Cell.SurfaceNormal.GetSafeNormal();
			if (SurfaceNormal.IsNearlyZero() || SurfaceNormal.ContainsNaN())
			{
				continue;
			}

			QueryCenter = Cell.WorldPosition + SurfaceNormal * FMath::Max(1.0f, ForceQueryHalfHeight);
			QueryRotation = FRotationMatrix::MakeFromZ(SurfaceNormal).ToQuat();
			QueryShape = FCollisionShape::MakeBox(FVector(
				GridSize * 0.55f,
				GridSize * 0.55f,
				FMath::Max(1.0f, ForceQueryHalfHeight)));
		}

		const bool bNearSource = FVector::DistSquared(Cell.WorldPosition, GetActorLocation())
			<= FMath::Square(FMath::Max(0.0f, SourceForceRadius));
		const float SourceMultiplier = bNearSource ? FMath::Max(1.0f, SourceForceMultiplier) : 1.0f;
		if (bNearSource && !SourceDirection.IsNearlyZero())
		{
			FlowDirection = FMath::Lerp(
				FlowDirection,
				SourceDirection,
				FMath::Clamp(SourceDirectionBlend, 0.0f, 1.0f)).GetSafeNormal();
		}
		if (FlowDirection.IsNearlyZero() || FlowDirection.ContainsNaN())
		{
			continue;
		}

		TArray<FOverlapResult> OverlapResults;
		World->OverlapMultiByObjectType(
			OverlapResults,
			QueryCenter,
			QueryRotation,
			ObjectQueryParams,
			QueryShape,
			QueryParams);
		for (const FOverlapResult& OverlapResult : OverlapResults)
		{
			AActor* OverlappingActor = OverlapResult.GetActor();
			UPrimitiveComponent* OverlappingComponent = OverlapResult.GetComponent();
			if (!IsValid(OverlappingActor) || OverlappingActor == this)
			{
				continue;
			}

			const FVector TargetLocation = IsValid(OverlappingComponent)
				? OverlappingComponent->GetComponentLocation()
				: OverlappingActor->GetActorLocation();
			const float ProximityWeight = 1.0f - FMath::Clamp(
				FVector::Distance(TargetLocation, QueryCenter) / FMath::Max(GridSize * 1.5f, 1.0f),
				0.0f,
				0.95f);
			if (ACharacter* Character = Cast<ACharacter>(OverlappingActor))
			{
				AddWaterForceSample(
					CharacterForces.FindOrAdd(Character),
					FlowDirection,
					FillAlpha,
					ProximityWeight,
					SourceMultiplier);
			}
			else if (IsValid(OverlappingComponent) && OverlappingComponent->IsSimulatingPhysics())
			{
				AddWaterForceSample(
					PhysicsForces.FindOrAdd(OverlappingComponent),
					FlowDirection,
					FillAlpha,
					ProximityWeight,
					SourceMultiplier);
			}
		}
	}

	const float SafeInterval = FMath::Max(0.02f, ForceUpdateInterval);
	for (const TPair<TWeakObjectPtr<ACharacter>, FWaterForceAccumulator>& CharacterForcePair : CharacterForces)
	{
		ACharacter* Character = CharacterForcePair.Key.Get();
		UCharacterMovementComponent* CharacterMovement = Character ? Character->GetCharacterMovement() : nullptr;
		FVector WaterForce;
		if (IsValid(CharacterMovement)
			&& ResolveWaterForce(
				CharacterForcePair.Value,
				CharacterForce,
				MaximumWaterForce,
				WaterForce))
		{
			CharacterMovement->AddImpulse(WaterForce * SafeInterval, false);
		}
	}

	for (const TPair<TWeakObjectPtr<UPrimitiveComponent>, FWaterForceAccumulator>& PhysicsForcePair : PhysicsForces)
	{
		UPrimitiveComponent* PhysicsComponent = PhysicsForcePair.Key.Get();
		FVector WaterForce;
		if (IsValid(PhysicsComponent)
			&& PhysicsComponent->IsSimulatingPhysics()
			&& ResolveWaterForce(
				PhysicsForcePair.Value,
				PhysicsForce,
				MaximumWaterForce,
				WaterForce))
		{
			PhysicsComponent->AddImpulse(WaterForce * SafeInterval, NAME_None, false);
		}
	}

	ProcessMagmaContacts(SafeInterval);
	ProcessFireContacts(SafeInterval);
}

void AVeilstoneWaterFlow::ProcessMagmaContacts(const float StepDuration)
{
	UWorld* World = GetWorld();
	if (!World
		|| !SurfaceFlowComponent
		|| bHasStopped
		|| !FMath::IsFinite(StepDuration)
		|| StepDuration <= 0.0f)
	{
		return;
	}

	UVeilstoneElementFlowSubsystem* FlowSubsystem = World->GetSubsystem<UVeilstoneElementFlowSubsystem>();
	if (!FlowSubsystem)
	{
		return;
	}

	TArray<AActor*> RegisteredMagmaActors;
	FlowSubsystem->GetFlowActorsOfClass(AVeilstoneMagmaFlow::StaticClass(), RegisteredMagmaActors);
	if (RegisteredMagmaActors.IsEmpty())
	{
		return;
	}

	TArray<FVeilstoneSurfaceFlowCell> ActiveWaterCells;
	SurfaceFlowComponent->GetActiveFlowCells(ActiveWaterCells);
	if (ActiveWaterCells.IsEmpty())
	{
		return;
	}

	const float DrainStrength = GetDrainStrength();
	const float SafeContactRadiusScale = FMath::IsFinite(MagmaContactRadiusScale)
		? FMath::Clamp(MagmaContactRadiusScale, 0.1f, 1.0f)
		: 0.70f;
	const float ContactRadius = SurfaceFlowComponent->GetGridSize() * SafeContactRadiusScale;
	const int32 SampleCount = FMath::Min(
		ActiveWaterCells.Num(),
		FMath::Max(1, MaxMagmaInteractionCells));
	for (int32 SampleIndex = 0; SampleIndex < SampleCount; ++SampleIndex)
	{
		const int32 CellIndex = FMath::Min(
			ActiveWaterCells.Num() - 1,
			FMath::FloorToInt(static_cast<float>(SampleIndex) * ActiveWaterCells.Num() / SampleCount));
		const FVeilstoneSurfaceFlowCell& WaterCell = ActiveWaterCells[CellIndex];
		if (!FMath::IsFinite(WaterCell.MaterialAmount)
			|| WaterCell.WorldPosition.ContainsNaN())
		{
			continue;
		}

		const float WaterFill = FMath::Clamp(WaterCell.MaterialAmount * DrainStrength, 0.0f, 1.0f);
		if (WaterFill < FMath::Max(0.0f, MinimumWaterFillForMagmaContact))
		{
			continue;
		}

		for (AActor* RegisteredMagmaActor : RegisteredMagmaActors)
		{
			AVeilstoneMagmaFlow* MagmaFlow = Cast<AVeilstoneMagmaFlow>(RegisteredMagmaActor);
			if (IsValid(MagmaFlow))
			{
				MagmaFlow->ApplyWaterContactAtLocation(
					WaterCell.WorldPosition,
					WaterFill,
					ContactRadius,
					StepDuration);
			}
		}
	}
}

void AVeilstoneWaterFlow::ProcessFireContacts(const float StepDuration)
{
	UWorld* World = GetWorld();
	if (!World
		|| !SurfaceFlowComponent
		|| bHasStopped
		|| !FMath::IsFinite(StepDuration)
		|| StepDuration <= 0.0f)
	{
		return;
	}

	UVeilstoneElementFlowSubsystem* InteractionSubsystem =
		World->GetSubsystem<UVeilstoneElementFlowSubsystem>();
	if (!InteractionSubsystem)
	{
		return;
	}

	TArray<AActor*> RegisteredFireActors;
	InteractionSubsystem->GetInteractionActorsOfClass(
		AVeilstoneFireVolume::StaticClass(),
		RegisteredFireActors,
		FMath::Max(1, MaxFireInteractionActors));
	if (RegisteredFireActors.IsEmpty())
	{
		return;
	}

	TArray<FVeilstoneSurfaceFlowCell> ActiveWaterCells;
	SurfaceFlowComponent->GetActiveFlowCells(ActiveWaterCells);
	if (ActiveWaterCells.IsEmpty())
	{
		return;
	}

	const float DrainStrength = GetDrainStrength();
	const float SafeContactRadiusScale = FMath::IsFinite(FireContactRadiusScale)
		? FMath::Max(0.1f, FireContactRadiusScale)
		: 0.55f;
	const float ContactRadius = SurfaceFlowComponent->GetGridSize() * SafeContactRadiusScale;
	const int32 SampleCount = FMath::Min(
		ActiveWaterCells.Num(),
		FMath::Max(1, MaxFireInteractionCells));
	const float SamplesForFullStrength = FMath::IsFinite(FireContactSamplesForFullStrength)
		? FMath::Max(1.0f, FireContactSamplesForFullStrength)
		: 2.0f;

	for (AActor* RegisteredFireActor : RegisteredFireActors)
	{
		AVeilstoneFireVolume* FireVolumeActor = Cast<AVeilstoneFireVolume>(RegisteredFireActor);
		if (!IsValid(FireVolumeActor))
		{
			continue;
		}

		float AccumulatedContactStrength = 0.0f;
		FVector WeightedContactLocation = FVector::ZeroVector;
		for (int32 SampleIndex = 0; SampleIndex < SampleCount; ++SampleIndex)
		{
			const int32 CellIndex = FMath::Min(
				ActiveWaterCells.Num() - 1,
				FMath::FloorToInt(static_cast<float>(SampleIndex) * ActiveWaterCells.Num() / SampleCount));
			const FVeilstoneSurfaceFlowCell& WaterCell = ActiveWaterCells[CellIndex];
			if (!FMath::IsFinite(WaterCell.MaterialAmount) || WaterCell.WorldPosition.ContainsNaN())
			{
				continue;
			}

			const float WaterFill = FMath::Clamp(WaterCell.MaterialAmount * DrainStrength, 0.0f, 1.0f);
			if (WaterFill < FMath::Clamp(MinimumWaterFillForFireContact, 0.0f, 1.0f))
			{
				continue;
			}

			float ProximityWeight = 0.0f;
			FVector ContactLocation;
			if (!FireVolumeActor->EvaluateWaterContact(
					WaterCell.WorldPosition,
					ContactRadius,
					ProximityWeight,
					ContactLocation))
			{
				continue;
			}

			const float SampleStrength = WaterFill * FMath::Clamp(ProximityWeight, 0.0f, 1.0f);
			if (!FMath::IsFinite(SampleStrength) || SampleStrength <= KINDA_SMALL_NUMBER)
			{
				continue;
			}

			AccumulatedContactStrength += SampleStrength;
			WeightedContactLocation += ContactLocation * SampleStrength;
		}

		if (AccumulatedContactStrength <= KINDA_SMALL_NUMBER)
		{
			continue;
		}

		const FVector AggregateContactLocation =
			WeightedContactLocation / AccumulatedContactStrength;
		const float AggregateContactStrength = FMath::Clamp(
			AccumulatedContactStrength / SamplesForFullStrength,
			0.0f,
			1.0f);
		if (!AggregateContactLocation.ContainsNaN())
		{
			FireVolumeActor->ApplyWaterSuppression(
				AggregateContactStrength,
				AggregateContactLocation,
				StepDuration);
		}
	}
}

void AVeilstoneWaterFlow::UpdateDrain()
{
	if (!bIsDraining || bHasStopped)
	{
		GetWorldTimerManager().ClearTimer(DrainTimerHandle);
		return;
	}

	DrainElapsed += FMath::Max(0.02f, DrainUpdateInterval);
	const float SafeDrainDuration = FMath::Max(0.01f, PostSourceDrainDuration);
	const float DrainAlpha = FMath::Clamp(DrainElapsed / SafeDrainDuration, 0.0f, 1.0f);
	UpdateMaterialParameters(DrainAlpha);
	RebuildVisualInstances(true);
	if (DrainAlpha >= 1.0f)
	{
		FinishDrain();
	}
}

void AVeilstoneWaterFlow::FinishDrain()
{
	if (bHasStopped)
	{
		return;
	}

	bHasStopped = true;
	GetWorldTimerManager().ClearTimer(ForceTimerHandle);
	GetWorldTimerManager().ClearTimer(DrainTimerHandle);
	UnregisterActiveFlow();
	UpdateMaterialParameters(1.0f);
	SurfaceFlowComponent->ClearFlow();
	WaterSurfaceInstances->ClearInstances();
	WaterFallInstances->ClearInstances();
	OnWaterStopped();
	if (IsValid(this))
	{
		Destroy();
	}
}

float AVeilstoneWaterFlow::GetDrainStrength() const
{
	if (!bIsDraining)
	{
		return 1.0f;
	}

	return 1.0f - FMath::Clamp(
		DrainElapsed / FMath::Max(0.01f, PostSourceDrainDuration),
		0.0f,
		1.0f);
}

void AVeilstoneWaterFlow::RegisterActiveFlow()
{
	if (UWorld* World = GetWorld())
	{
		if (UVeilstoneElementFlowSubsystem* FlowSubsystem = World->GetSubsystem<UVeilstoneElementFlowSubsystem>())
		{
			FlowSubsystem->RegisterFlowActor(this);
		}
	}
}

void AVeilstoneWaterFlow::UnregisterActiveFlow()
{
	if (UWorld* World = GetWorld())
	{
		if (UVeilstoneElementFlowSubsystem* FlowSubsystem = World->GetSubsystem<UVeilstoneElementFlowSubsystem>())
		{
			FlowSubsystem->UnregisterFlowActor(this);
		}
	}
}
