// Copyright Epic Games, Inc. All Rights Reserved.

#include "Elements/Magma/VeilstoneMagmaFlow.h"

#include "CollisionQueryParams.h"
#include "Combat/VeilstoneDamageableTarget.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Elements/Flow/VeilstoneSurfaceFlowComponent.h"
#include "Elements/Flow/VeilstoneSurfaceFlowTypes.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/RotationMatrix.h"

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
	StartDamageTimer();
	RebuildVisualInstances(true);
	OnMagmaStarted();
}

void AVeilstoneMagmaFlow::InitializeVisualMaterial()
{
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
	if (!SurfaceFlowComponent || !MagmaSurfaceInstances || !MagmaFallInstances)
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
	for (const FVeilstoneSurfaceFlowCell& Cell : ActiveCells)
	{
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
		if (Cell.MaterialAmount < FMath::Max(0.0f, MinimumDamageFill))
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
	UpdateMaterialParameters(1.0f);
	SurfaceFlowComponent->ClearFlow();
	MagmaSurfaceInstances->ClearInstances();
	MagmaFallInstances->ClearInstances();
	OnMagmaStopped();
	if (IsValid(this))
	{
		Destroy();
	}
}
