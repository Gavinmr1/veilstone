// Copyright Epic Games, Inc. All Rights Reserved.

#include "Elements/Magma/VeilstoneMagmaFlow.h"

#include "CollisionQueryParams.h"
#include "Combat/VeilstoneDamageableTarget.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Elements/Flow/VeilstoneElementFlowSubsystem.h"
#include "Elements/Flow/VeilstoneSurfaceFlowComponent.h"
#include "Elements/Flow/VeilstoneSurfaceFlowTypes.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/RotationMatrix.h"
#include "UObject/ConstructorHelpers.h"

AVeilstoneMagmaFlow::AVeilstoneMagmaFlow()
{
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(SceneRoot);

	SurfaceFlowComponent = CreateDefaultSubobject<UVeilstoneSurfaceFlowComponent>(TEXT("SurfaceFlowComponent"));

	MagmaSurfaceInstances = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("MagmaSurfaceInstances"));
	MagmaSurfaceInstances->SetupAttachment(SceneRoot);
	MagmaSurfaceInstances->SetMobility(EComponentMobility::Movable);
	MagmaSurfaceInstances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MagmaSurfaceInstances->SetGenerateOverlapEvents(false);
	MagmaSurfaceInstances->SetCanEverAffectNavigation(false);
	MagmaSurfaceInstances->SetCastShadow(false);
	MagmaSurfaceInstances->SetNumCustomDataFloats(1);

	MagmaFallInstances = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("MagmaFallInstances"));
	MagmaFallInstances->SetupAttachment(SceneRoot);
	MagmaFallInstances->SetMobility(EComponentMobility::Movable);
	MagmaFallInstances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MagmaFallInstances->SetGenerateOverlapEvents(false);
	MagmaFallInstances->SetCanEverAffectNavigation(false);
	MagmaFallInstances->SetCastShadow(false);
	MagmaFallInstances->SetNumCustomDataFloats(1);

	SolidifiedRockInstances = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("SolidifiedRockInstances"));
	SolidifiedRockInstances->SetupAttachment(SceneRoot);
	SolidifiedRockInstances->SetMobility(EComponentMobility::Movable);
	SolidifiedRockInstances->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	SolidifiedRockInstances->SetCollisionObjectType(ECC_WorldStatic);
	SolidifiedRockInstances->SetCollisionResponseToAllChannels(ECR_Block);
	SolidifiedRockInstances->SetGenerateOverlapEvents(false);
	SolidifiedRockInstances->SetSimulatePhysics(false);
	SolidifiedRockInstances->SetCanEverAffectNavigation(false);
	SolidifiedRockInstances->SetCastShadow(true);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> RockMeshFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (RockMeshFinder.Succeeded())
	{
		SolidifiedRockInstances->SetStaticMesh(RockMeshFinder.Object);
	}
}

void AVeilstoneMagmaFlow::BeginPlay()
{
	Super::BeginPlay();

	SurfaceFlowComponent->OnFlowUpdated().AddUObject(this, &AVeilstoneMagmaFlow::HandleFlowUpdated);
	InitializeVisualMaterial();
	if (bAutoStartForTesting)
	{
		StartFlowForTesting();
	}
}

void AVeilstoneMagmaFlow::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(DamageTimerHandle);
	GetWorldTimerManager().ClearTimer(CoolingTimerHandle);
	GetWorldTimerManager().ClearTimer(RockCleanupTimerHandle);
	UnregisterActiveFlow();
	if (SurfaceFlowComponent)
	{
		SurfaceFlowComponent->OnFlowUpdated().RemoveAll(this);
	}

	Super::EndPlay(EndPlayReason);
}

void AVeilstoneMagmaFlow::InitializeFromPortalTarget(
	const FVeilstonePortalTarget& Target,
	const float PortalWidth,
	const float PortalHeight)
{
	if (!Target.bIsValid
		|| PortalWidth <= 0.0f
		|| PortalHeight <= 0.0f
		|| bHasStarted
		|| bIsCooling
		|| bHasStopped)
	{
		Destroy();
		return;
	}

	SetActorLocationAndRotation(Target.Location, Target.Rotation);
	if (!SurfaceFlowComponent->InitializeSource(Target.Location, Target.SurfaceNormal, PortalWidth, this))
	{
		Destroy();
		return;
	}

	StartInitializedFlow();
}

void AVeilstoneMagmaFlow::OnPortalClosed()
{
	if (!bHasStarted || bIsCooling || bHasStopped)
	{
		return;
	}

	SurfaceFlowComponent->StopSource();
	bIsCooling = true;
	CoolingElapsed = 0.0f;
	OnMagmaCooling();
	if (!IsValid(this))
	{
		return;
	}

	if (DamageDuringCoolingDuration <= 0.0f)
	{
		bDamageActive = false;
		GetWorldTimerManager().ClearTimer(DamageTimerHandle);
	}

	const float SafeCoolingDuration = FMath::Max(0.0f, CoolingDuration);
	if (SafeCoolingDuration <= 0.0f)
	{
		FinishCooling();
		return;
	}

	GetWorldTimerManager().SetTimer(
		CoolingTimerHandle,
		this,
		&AVeilstoneMagmaFlow::UpdateCooling,
		FMath::Max(0.02f, CoolingUpdateInterval),
		true);
}

bool AVeilstoneMagmaFlow::StartFlowForTesting()
{
	if (bHasStarted || bIsCooling || bHasStopped || !SurfaceFlowComponent)
	{
		return false;
	}

	if (!SurfaceFlowComponent->InitializeSource(
		GetActorLocation(),
		GetActorUpVector(),
		TestSourceWidth,
		this))
	{
		return false;
	}

	StartInitializedFlow();
	return true;
}

void AVeilstoneMagmaFlow::StopFlowForTesting()
{
	OnPortalClosed();
}

void AVeilstoneMagmaFlow::ApplyWaterContactAtLocation(
	const FVector ContactLocation,
	const float WaterFill,
	const float ContactRadius,
	const float ContactDuration)
{
	if (!bHasStarted
		|| bHasStopped
		|| !SurfaceFlowComponent
		|| ContactLocation.ContainsNaN()
		|| !FMath::IsFinite(WaterFill)
		|| !FMath::IsFinite(ContactRadius)
		|| !FMath::IsFinite(ContactDuration)
		|| WaterFill <= 0.0f
		|| ContactRadius <= 0.0f
		|| ContactDuration <= 0.0f)
	{
		return;
	}

	TArray<FVeilstoneSurfaceFlowCell> NearbyMagmaCells;
	SurfaceFlowComponent->FindActiveCellsWithinRadius(
		ContactLocation,
		ContactRadius,
		FMath::Max(1, MaxWaterContactCellsPerSample),
		NearbyMagmaCells);
	const float SafeWaterCoolingRate = FMath::IsFinite(WaterCoolingRate)
		? FMath::Max(0.0f, WaterCoolingRate)
		: 1.25f;
	const float CoolingAmount = SafeWaterCoolingRate * ContactDuration;
	if (CoolingAmount <= 0.0f)
	{
		return;
	}

	bool bSolidifiedAnyCell = false;
	for (const FVeilstoneSurfaceFlowCell& MagmaCell : NearbyMagmaCells)
	{
		if (IsCellSolidified(MagmaCell.Key))
		{
			continue;
		}

		if (!FMath::IsFinite(MagmaCell.MaterialAmount)
			|| MagmaCell.WorldPosition.ContainsNaN())
		{
			continue;
		}

		const float MagmaFill = FMath::Clamp(MagmaCell.MaterialAmount, 0.0f, 1.0f);
		if (MagmaFill < FMath::Max(0.0f, MinimumMagmaFillForWaterCooling))
		{
			continue;
		}

		const float ProximityWeight = 1.0f - FMath::Clamp(
			FVector::Distance(ContactLocation, MagmaCell.WorldPosition) / ContactRadius,
			0.0f,
			1.0f);
		const float ContactStrength = FMath::Clamp(WaterFill, 0.0f, 1.0f)
			* MagmaFill
			* ProximityWeight;
		if (!FMath::IsFinite(ContactStrength) || ContactStrength <= KINDA_SMALL_NUMBER)
		{
			continue;
		}

		FVeilstoneMagmaCellThermalState& ThermalState = MagmaCellThermalStates.FindOrAdd(MagmaCell.Key);
		ThermalState.WorldPosition = MagmaCell.WorldPosition;
		ThermalState.SurfaceNormal = MagmaCell.SurfaceNormal.GetSafeNormal();
		if (ThermalState.Phase == EVeilstoneMagmaCellThermalPhase::Hot)
		{
			ThermalState.Phase = EVeilstoneMagmaCellThermalPhase::CoolingFromWater;
			OnMagmaWaterContact(MagmaCell.WorldPosition, ContactStrength);
			if (!IsValid(this))
			{
				return;
			}
		}

		const float PreviousCooling = FMath::IsFinite(ThermalState.AccumulatedWaterCooling)
			? FMath::Max(0.0f, ThermalState.AccumulatedWaterCooling)
			: 0.0f;
		ThermalState.AccumulatedWaterCooling = FMath::Max(
			0.0f,
			PreviousCooling + ContactStrength * CoolingAmount);
		const float SafeSolidificationThreshold = FMath::IsFinite(SolidificationThreshold)
			? FMath::Max(KINDA_SMALL_NUMBER, SolidificationThreshold)
			: 1.0f;
		if (ThermalState.AccumulatedWaterCooling < SafeSolidificationThreshold)
		{
			continue;
		}

		ThermalState.Phase = EVeilstoneMagmaCellThermalPhase::Solidified;
		ThermalState.SolidifiedWorldTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
		bSolidifiedAnyCell = true;
		OnMagmaCellSolidified(MagmaCell.WorldPosition);
		if (!IsValid(this))
		{
			return;
		}
	}

	if (bSolidifiedAnyCell)
	{
		RebuildVisualInstances(true);
		ScheduleRockCleanup();
	}
}

void AVeilstoneMagmaFlow::StartInitializedFlow()
{
	if (bHasStarted || !SurfaceFlowComponent)
	{
		return;
	}

	bHasStarted = true;
	bDamageActive = true;
	CoolingElapsed = 0.0f;
	UpdateMaterialParameters(0.0f);
	SurfaceFlowComponent->StartSource();
	RegisterActiveFlow();
	StartDamageTimer();
	RebuildVisualInstances(true);
	OnMagmaStarted();
}

void AVeilstoneMagmaFlow::InitializeVisualMaterial()
{
	if (CooledRockMaterial && SolidifiedRockInstances)
	{
		SolidifiedRockInstances->SetMaterial(0, CooledRockMaterial);
	}

	if (MagmaMaterialInstance)
	{
		return;
	}

	UMaterialInterface* MaterialTemplate = MagmaMaterial;
	if (!MaterialTemplate && MagmaSurfaceInstances)
	{
		MaterialTemplate = MagmaSurfaceInstances->GetMaterial(0);
	}
	if (!MaterialTemplate)
	{
		return;
	}

	MagmaMaterialInstance = UMaterialInstanceDynamic::Create(MaterialTemplate, this);
	MagmaSurfaceInstances->SetMaterial(0, MagmaMaterialInstance);
	MagmaFallInstances->SetMaterial(0, MagmaMaterialInstance);
	const float CoolingAlpha = bIsCooling
		? FMath::Clamp(CoolingElapsed / FMath::Max(0.01f, CoolingDuration), 0.0f, 1.0f)
		: 0.0f;
	UpdateMaterialParameters(CoolingAlpha);
}

void AVeilstoneMagmaFlow::HandleFlowUpdated()
{
	RebuildVisualInstances();
}

void AVeilstoneMagmaFlow::RebuildVisualInstances(const bool bForceUpdate)
{
	if (!SurfaceFlowComponent || !MagmaSurfaceInstances || !MagmaFallInstances || !SolidifiedRockInstances)
	{
		return;
	}

	const uint32 FlowRevision = SurfaceFlowComponent->GetFlowRevision();
	if (!bForceUpdate && FlowRevision == LastRenderedFlowRevision)
	{
		return;
	}

	LastRenderedFlowRevision = FlowRevision;
	MagmaSurfaceInstances->ClearInstances();
	MagmaFallInstances->ClearInstances();
	SolidifiedRockInstances->ClearInstances();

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
	const float RequestedGridSize = SurfaceFlowComponent->GetGridSize();
	const float GridSize = FMath::IsFinite(RequestedGridSize)
		? FMath::Max(10.0f, RequestedGridSize)
		: 50.0f;
	for (const FVeilstoneSurfaceFlowCell& Cell : ActiveCells)
	{
		if (IsCellSolidified(Cell.Key))
		{
			continue;
		}

		const float FillAlpha = FMath::Clamp(Cell.MaterialAmount, 0.0f, 1.0f);
		const float VisualFillAlpha = FMath::Sqrt(FillAlpha);
		if (Cell.bFallingTransition)
		{
			const FVector FallVector = Cell.WorldPosition - Cell.TransitionStartPosition;
			const float FallLength = FallVector.Size();
			if (FallLength > KINDA_SMALL_NUMBER && !FallVector.ContainsNaN())
			{
				const float FallRadius =
					GridSize * FMath::Max(0.05f, FallWidthFraction)
					* FMath::Lerp(0.5f, 1.0f, VisualFillAlpha);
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
		MagmaSurfaceInstances->AddInstances(SurfaceTransforms, false, true, false);
		for (int32 InstanceIndex = 0; InstanceIndex < SurfaceFillValues.Num(); ++InstanceIndex)
		{
			MagmaSurfaceInstances->SetCustomDataValue(
				InstanceIndex,
				0,
				SurfaceFillValues[InstanceIndex],
				InstanceIndex == SurfaceFillValues.Num() - 1);
		}
	}
	if (!FallTransforms.IsEmpty())
	{
		MagmaFallInstances->AddInstances(FallTransforms, false, true, false);
		for (int32 InstanceIndex = 0; InstanceIndex < FallFillValues.Num(); ++InstanceIndex)
		{
			MagmaFallInstances->SetCustomDataValue(
				InstanceIndex,
				0,
				FallFillValues[InstanceIndex],
				InstanceIndex == FallFillValues.Num() - 1);
		}
	}

	TArray<FTransform> RockTransforms;
	RockTransforms.Reserve(MagmaCellThermalStates.Num());
	const float RockThickness = FMath::IsFinite(SolidifiedRockThickness)
		? FMath::Max(1.0f, SolidifiedRockThickness)
		: 15.0f;
	const float SafeRockOverlapScale = FMath::IsFinite(SolidifiedRockOverlapScale)
		? FMath::Max(1.0f, SolidifiedRockOverlapScale)
		: 1.05f;
	const float RockFootprint = GridSize * SafeRockOverlapScale;
	for (const TPair<FIntVector, FVeilstoneMagmaCellThermalState>& ThermalStatePair : MagmaCellThermalStates)
	{
		const FVeilstoneMagmaCellThermalState& ThermalState = ThermalStatePair.Value;
		if (ThermalState.Phase != EVeilstoneMagmaCellThermalPhase::Solidified)
		{
			continue;
		}

		const FVector SafeNormal = ThermalState.SurfaceNormal.GetSafeNormal();
		if (SafeNormal.IsNearlyZero()
			|| SafeNormal.ContainsNaN()
			|| ThermalState.WorldPosition.ContainsNaN())
		{
			continue;
		}

		RockTransforms.Emplace(
			FRotationMatrix::MakeFromZ(SafeNormal).ToQuat(),
			ThermalState.WorldPosition + SafeNormal * (RockThickness * 0.5f),
			FVector(RockFootprint, RockFootprint, RockThickness) / 100.0f);
	}
	if (!RockTransforms.IsEmpty())
	{
		SolidifiedRockInstances->AddInstances(RockTransforms, false, true, false);
	}
}

void AVeilstoneMagmaFlow::UpdateMaterialParameters(const float CoolingAlpha)
{
	if (!MagmaMaterialInstance)
	{
		InitializeVisualMaterial();
	}
	if (!MagmaMaterialInstance)
	{
		return;
	}

	const float SafeCoolingAlpha = FMath::Clamp(CoolingAlpha, 0.0f, 1.0f);
	MagmaMaterialInstance->SetVectorParameterValue(TEXT("HotColor"), HotColor);
	MagmaMaterialInstance->SetVectorParameterValue(TEXT("CrustColor"), CrustColor);
	MagmaMaterialInstance->SetVectorParameterValue(
		TEXT("MagmaColor"),
		FLinearColor::LerpUsingHSV(HotColor, CrustColor, SafeCoolingAlpha));
	MagmaMaterialInstance->SetScalarParameterValue(
		TEXT("EmissiveStrength"),
		FMath::Lerp(FMath::Max(0.0f, HotEmissiveStrength), 0.0f, SafeCoolingAlpha));
	MagmaMaterialInstance->SetScalarParameterValue(TEXT("CoolingAlpha"), SafeCoolingAlpha);
	MagmaMaterialInstance->SetScalarParameterValue(
		TEXT("FlowSpeed"),
		FMath::Max(0.0f, FlowSpeed) * (1.0f - SafeCoolingAlpha));
}

void AVeilstoneMagmaFlow::StartDamageTimer()
{
	if (!bDamageActive || DamagePerSecond <= 0.0f || DamageInterval <= 0.0f)
	{
		return;
	}

	if (!GetWorldTimerManager().IsTimerActive(DamageTimerHandle))
	{
		GetWorldTimerManager().SetTimer(
			DamageTimerHandle,
			this,
			&AVeilstoneMagmaFlow::ApplyMagmaDamage,
			DamageInterval,
			true);
	}
}

void AVeilstoneMagmaFlow::ApplyMagmaDamage()
{
	UWorld* World = GetWorld();
	if (!World || !bDamageActive || bHasStopped || !SurfaceFlowComponent)
	{
		GetWorldTimerManager().ClearTimer(DamageTimerHandle);
		return;
	}

	TArray<FVeilstoneSurfaceFlowCell> ActiveCells;
	SurfaceFlowComponent->GetActiveFlowCells(ActiveCells);
	TSet<TWeakObjectPtr<AActor>> CandidateTargets;
	FCollisionObjectQueryParams ObjectQueryParams;
	ObjectQueryParams.AddObjectTypesToQuery(ECC_WorldStatic);
	ObjectQueryParams.AddObjectTypesToQuery(ECC_WorldDynamic);
	ObjectQueryParams.AddObjectTypesToQuery(ECC_Pawn);
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(VeilstoneMagmaDamage), false, this);
	QueryParams.AddIgnoredActor(this);
	QueryParams.AddIgnoredActor(GetOwner());
	const float GridSize = SurfaceFlowComponent->GetGridSize();
	const float DamageHalfHeight = FMath::Max(15.0f, MaximumPatchThickness);
	const FCollisionShape DamageShape = FCollisionShape::MakeBox(
		FVector(GridSize * 0.52f, GridSize * 0.52f, DamageHalfHeight));
	for (const FVeilstoneSurfaceFlowCell& Cell : ActiveCells)
	{
		if (IsCellSolidified(Cell.Key)
			|| Cell.MaterialAmount < FMath::Max(0.0f, MinimumDamageFill))
		{
			continue;
		}

		const FVector SafeNormal = Cell.SurfaceNormal.GetSafeNormal();
		if (SafeNormal.IsNearlyZero())
		{
			continue;
		}

		TArray<FOverlapResult> OverlapResults;
		World->OverlapMultiByObjectType(
			OverlapResults,
			Cell.WorldPosition + SafeNormal * DamageHalfHeight,
			FRotationMatrix::MakeFromZ(SafeNormal).ToQuat(),
			ObjectQueryParams,
			DamageShape,
			QueryParams);
		for (const FOverlapResult& OverlapResult : OverlapResults)
		{
			AActor* OverlappingActor = OverlapResult.GetActor();
			const bool bEligibleDamageable =
				OverlappingActor && OverlappingActor->IsA<AVeilstoneDamageableTarget>();
			const bool bEligibleCharacter =
				bDamageCharacters && OverlappingActor && OverlappingActor->IsA<ACharacter>();
			if (bEligibleDamageable || bEligibleCharacter)
			{
				CandidateTargets.Add(OverlappingActor);
			}
		}
	}

	const float DamageAmount = FMath::Max(0.0f, DamagePerSecond) * FMath::Max(0.0f, DamageInterval);
	const TArray<TWeakObjectPtr<AActor>> DamageTargetsSnapshot = CandidateTargets.Array();
	for (const TWeakObjectPtr<AActor>& TargetReference : DamageTargetsSnapshot)
	{
		AActor* TargetActor = TargetReference.Get();
		if (!IsValid(TargetActor))
		{
			continue;
		}

		if (AVeilstoneDamageableTarget* DamageableTarget = Cast<AVeilstoneDamageableTarget>(TargetActor))
		{
			if (!DamageableTarget->IsDead())
			{
				DamageableTarget->ApplyVeilstoneDamage(DamageAmount, this);
			}
		}
		else if (bDamageCharacters && TargetActor->IsA<ACharacter>())
		{
			UGameplayStatics::ApplyDamage(TargetActor, DamageAmount, nullptr, this, nullptr);
		}
	}
}

void AVeilstoneMagmaFlow::UpdateCooling()
{
	if (!bIsCooling || bHasStopped)
	{
		GetWorldTimerManager().ClearTimer(CoolingTimerHandle);
		return;
	}

	CoolingElapsed += FMath::Max(0.02f, CoolingUpdateInterval);
	if (bDamageActive && CoolingElapsed >= FMath::Max(0.0f, DamageDuringCoolingDuration))
	{
		bDamageActive = false;
		GetWorldTimerManager().ClearTimer(DamageTimerHandle);
	}

	const float SafeCoolingDuration = FMath::Max(0.01f, CoolingDuration);
	const float CoolingAlpha = FMath::Clamp(CoolingElapsed / SafeCoolingDuration, 0.0f, 1.0f);
	UpdateMaterialParameters(CoolingAlpha);
	if (CoolingAlpha >= 1.0f)
	{
		FinishCooling();
	}
}

void AVeilstoneMagmaFlow::FinishCooling()
{
	if (bHasStopped)
	{
		return;
	}

	bHasStopped = true;
	bDamageActive = false;
	GetWorldTimerManager().ClearTimer(DamageTimerHandle);
	GetWorldTimerManager().ClearTimer(CoolingTimerHandle);
	UnregisterActiveFlow();
	UpdateMaterialParameters(1.0f);
	RemoveNonSolidThermalStates();
	SurfaceFlowComponent->ClearFlow();
	MagmaSurfaceInstances->ClearInstances();
	MagmaFallInstances->ClearInstances();
	RebuildVisualInstances(true);
	OnMagmaStopped();
	if (!IsValid(this))
	{
		return;
	}

	if (HasSolidifiedRock())
	{
		ScheduleRockCleanup();
	}
	else
	{
		Destroy();
	}
}

bool AVeilstoneMagmaFlow::IsCellSolidified(const FIntVector CellKey) const
{
	const FVeilstoneMagmaCellThermalState* ThermalState = MagmaCellThermalStates.Find(CellKey);
	return ThermalState && ThermalState->Phase == EVeilstoneMagmaCellThermalPhase::Solidified;
}

bool AVeilstoneMagmaFlow::HasSolidifiedRock() const
{
	for (const TPair<FIntVector, FVeilstoneMagmaCellThermalState>& ThermalStatePair : MagmaCellThermalStates)
	{
		if (ThermalStatePair.Value.Phase == EVeilstoneMagmaCellThermalPhase::Solidified)
		{
			return true;
		}
	}

	return false;
}

void AVeilstoneMagmaFlow::RemoveNonSolidThermalStates()
{
	for (auto ThermalStateIterator = MagmaCellThermalStates.CreateIterator(); ThermalStateIterator; ++ThermalStateIterator)
	{
		if (ThermalStateIterator.Value().Phase != EVeilstoneMagmaCellThermalPhase::Solidified)
		{
			ThermalStateIterator.RemoveCurrent();
		}
	}
}

void AVeilstoneMagmaFlow::ScheduleRockCleanup()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	GetWorldTimerManager().ClearTimer(RockCleanupTimerHandle);
	if (!HasSolidifiedRock())
	{
		if (bHasStopped)
		{
			Destroy();
		}
		return;
	}

	const float SafeLifetime = FMath::IsFinite(SolidifiedRockLifetime)
		? FMath::Max(0.0f, SolidifiedRockLifetime)
		: 20.0f;
	if (SafeLifetime <= 0.0f)
	{
		HandleRockCleanup();
		return;
	}

	double EarliestRemainingLifetime = SafeLifetime;
	const double CurrentTime = World->GetTimeSeconds();
	for (const TPair<FIntVector, FVeilstoneMagmaCellThermalState>& ThermalStatePair : MagmaCellThermalStates)
	{
		const FVeilstoneMagmaCellThermalState& ThermalState = ThermalStatePair.Value;
		if (ThermalState.Phase == EVeilstoneMagmaCellThermalPhase::Solidified)
		{
			const double SolidifiedTime = FMath::IsFinite(ThermalState.SolidifiedWorldTime)
				? ThermalState.SolidifiedWorldTime
				: CurrentTime;
			EarliestRemainingLifetime = FMath::Min(
				EarliestRemainingLifetime,
				FMath::Max(0.0, SafeLifetime - (CurrentTime - SolidifiedTime)));
		}
	}

	GetWorldTimerManager().SetTimer(
		RockCleanupTimerHandle,
		this,
		&AVeilstoneMagmaFlow::HandleRockCleanup,
		FMath::Max(0.01f, static_cast<float>(EarliestRemainingLifetime)),
		false);
}

void AVeilstoneMagmaFlow::HandleRockCleanup()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const double CurrentTime = World->GetTimeSeconds();
	const float SafeLifetime = FMath::IsFinite(SolidifiedRockLifetime)
		? FMath::Max(0.0f, SolidifiedRockLifetime)
		: 20.0f;
	bool bRemovedRock = false;
	for (auto ThermalStateIterator = MagmaCellThermalStates.CreateIterator(); ThermalStateIterator; ++ThermalStateIterator)
	{
		const FVeilstoneMagmaCellThermalState& ThermalState = ThermalStateIterator.Value();
		const double SolidifiedTime = FMath::IsFinite(ThermalState.SolidifiedWorldTime)
			? ThermalState.SolidifiedWorldTime
			: CurrentTime;
		if (ThermalState.Phase == EVeilstoneMagmaCellThermalPhase::Solidified
			&& (SafeLifetime <= 0.0f
				|| CurrentTime - SolidifiedTime >= SafeLifetime - KINDA_SMALL_NUMBER))
		{
			ThermalStateIterator.RemoveCurrent();
			bRemovedRock = true;
		}
	}

	if (bRemovedRock)
	{
		RebuildVisualInstances(true);
	}
	if (HasSolidifiedRock())
	{
		ScheduleRockCleanup();
	}
	else if (bHasStopped)
	{
		Destroy();
	}
}

void AVeilstoneMagmaFlow::RegisterActiveFlow()
{
	if (UWorld* World = GetWorld())
	{
		if (UVeilstoneElementFlowSubsystem* FlowSubsystem = World->GetSubsystem<UVeilstoneElementFlowSubsystem>())
		{
			FlowSubsystem->RegisterFlowActor(this);
		}
	}
}

void AVeilstoneMagmaFlow::UnregisterActiveFlow()
{
	if (UWorld* World = GetWorld())
	{
		if (UVeilstoneElementFlowSubsystem* FlowSubsystem = World->GetSubsystem<UVeilstoneElementFlowSubsystem>())
		{
			FlowSubsystem->UnregisterFlowActor(this);
		}
	}
}
