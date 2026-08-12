// Copyright Epic Games, Inc. All Rights Reserved.

#include "Elements/Ice/VeilstoneIceBlock.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"

AVeilstoneIceBlock::AVeilstoneIceBlock()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	IceMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("IceMesh"));
	SetRootComponent(IceMesh);
	IceMesh->SetCollisionProfileName(TEXT("BlockAll"));
	IceMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	IceMesh->SetSimulatePhysics(false);
	IceMesh->SetEnableGravity(true);
	IceMesh->SetMobility(EComponentMobility::Movable);
	IceMesh->SetCastShadow(true);
	IceMesh->SetNotifyRigidBodyCollision(true);
	IceMesh->OnComponentHit.AddDynamic(this, &AVeilstoneIceBlock::HandleIceMeshHit);
}

void AVeilstoneIceBlock::BeginPlay()
{
	Super::BeginPlay();
}

void AVeilstoneIceBlock::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!bIsGrowing)
	{
		SetActorTickEnabled(false);
		return;
	}

	GrowthElapsedTime += DeltaSeconds;
	const float Alpha = FMath::Clamp(GrowthElapsedTime / GrowthDuration, 0.0f, 1.0f);
	const float SmoothedAlpha = FMath::InterpEaseInOut(0.0f, 1.0f, Alpha, 2.0f);
	UpdateGrowthGeometry(ResolvedFinalLength * SmoothedAlpha);

	if (Alpha >= 1.0f)
	{
		CompleteGrowth();
	}
}

void AVeilstoneIceBlock::InitializeFromPortalTarget(const FVeilstonePortalTarget& Target)
{
	if (!Target.bIsValid)
	{
		return;
	}

	PortalSurfaceNormal = Target.SurfaceNormal.GetSafeNormal();
	PortalLocation = Target.Location;
	SurfaceType = ClassifySurface(PortalSurfaceNormal);
	GrowthElapsedTime = 0.0f;
	bHasBeenReleased = false;
	bCleanupStarted = false;
	GetWorldTimerManager().ClearTimer(SupportTimerHandle);

	IceMesh->SetSimulatePhysics(false);
	IceMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	IceMesh->SetEnableGravity(true);
	SetActorLocationAndRotation(PortalLocation, Target.Rotation);

	ResolvedFinalLength = ResolveMaximumLength(Target);
	UpdateGrowthGeometry(0.0f);

	const bool bEnableGrowthCollision = SurfaceType == EVeilstonePortalSurfaceType::Wall
		|| (SurfaceType == EVeilstonePortalSurfaceType::Floor && bEnableFloorPlatformDuringEmergence);
	if (bEnableGrowthCollision)
	{
		IceMesh->SetCollisionProfileName(TEXT("BlockAll"));
		IceMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	}

	if (GrowthDuration <= 0.0f || PortalSurfaceNormal.IsNearlyZero() || ResolvedFinalLength <= 0.0f)
	{
		CompleteGrowth();
		return;
	}

	bIsGrowing = true;
	SetActorTickEnabled(true);
}

void AVeilstoneIceBlock::SetPortalDimensions(float Width, float Height)
{
	IceWidth = FMath::Max(0.0f, Width);
	IceHeight = FMath::Max(0.0f, Height);
}

EVeilstonePortalSurfaceType AVeilstoneIceBlock::ClassifySurface(const FVector& SurfaceNormal) const
{
	const float NormalZ = SurfaceNormal.GetSafeNormal().Z;
	if (NormalZ >= FloorNormalThreshold)
	{
		return EVeilstonePortalSurfaceType::Floor;
	}

	if (NormalZ <= CeilingNormalThreshold)
	{
		return EVeilstonePortalSurfaceType::Ceiling;
	}

	constexpr float WallNormalZTolerance = 0.1f;
	if (FMath::Abs(NormalZ) <= WallNormalZTolerance)
	{
		return EVeilstonePortalSurfaceType::Wall;
	}

	return EVeilstonePortalSurfaceType::Sloped;
}

float AVeilstoneIceBlock::ResolveMaximumLength(const FVeilstonePortalTarget& Target) const
{
	UWorld* World = GetWorld();
	const float ClampedMaxLength = FMath::Max(0.0f, MaxLength);
	if (!World || PortalSurfaceNormal.IsNearlyZero() || ClampedMaxLength <= 0.0f)
	{
		return 0.0f;
	}

	const float TraceHalfThickness = FMath::Min(1.0f, ClampedMaxLength * 0.5f);
	const FVector TraceStart = PortalLocation + PortalSurfaceNormal * TraceHalfThickness;
	const FVector TraceEnd = PortalLocation + PortalSurfaceNormal * (ClampedMaxLength - TraceHalfThickness);
	const FVector TraceHalfExtents(
		TraceHalfThickness,
		FMath::Max(0.5f, IceWidth * 0.5f),
		FMath::Max(0.5f, IceHeight * 0.5f));

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(IceObstacleSweep), false);
	QueryParams.AddIgnoredActor(this);
	if (const AActor* PortalPreview = GetOwner())
	{
		QueryParams.AddIgnoredActor(PortalPreview);
		if (const AActor* OwningCharacter = PortalPreview->GetOwner())
		{
			QueryParams.AddIgnoredActor(OwningCharacter);
		}
	}

	FHitResult HitResult;
	const bool bHitObstacle = World->SweepSingleByChannel(
		HitResult,
		TraceStart,
		TraceEnd,
		Target.Rotation.Quaternion(),
		ECC_Visibility,
		FCollisionShape::MakeBox(TraceHalfExtents),
		QueryParams);
	if (!bHitObstacle || !HitResult.bBlockingHit)
	{
		return ClampedMaxLength;
	}

	const float ContactLength = HitResult.Distance + TraceHalfThickness * 2.0f;
	return FMath::Clamp(ContactLength - FMath::Max(0.0f, ObstacleClearance), 0.0f, ClampedMaxLength);
}

void AVeilstoneIceBlock::UpdateGrowthGeometry(float Length)
{
	const UStaticMesh* StaticMesh = IceMesh->GetStaticMesh();
	if (!StaticMesh)
	{
		return;
	}

	const FVector MeshSize = StaticMesh->GetBounds().BoxExtent * 2.0f;
	if (MeshSize.X <= UE_SMALL_NUMBER || MeshSize.Y <= UE_SMALL_NUMBER || MeshSize.Z <= UE_SMALL_NUMBER)
	{
		return;
	}

	const float ClampedLength = FMath::Clamp(Length, 0.0f, ResolvedFinalLength);
	constexpr float MinimumRenderedLength = 0.1f;
	SetActorScale3D(FVector(
		FMath::Max(ClampedLength, MinimumRenderedLength) / MeshSize.X,
		FMath::Max(0.0f, IceWidth) / MeshSize.Y,
		FMath::Max(0.0f, IceHeight) / MeshSize.Z));
	SetActorLocation(PortalLocation + PortalSurfaceNormal * (ClampedLength * 0.5f));
}

void AVeilstoneIceBlock::CompleteGrowth()
{
	bIsGrowing = false;
	UpdateGrowthGeometry(ResolvedFinalLength);
	SetActorTickEnabled(false);
	IceMesh->SetCollisionProfileName(TEXT("BlockAll"));
	IceMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	IceMesh->SetSimulatePhysics(false);

	if (SupportedLifetime <= 0.0f)
	{
		ReleaseSupport();
	}
	else
	{
		GetWorldTimerManager().SetTimer(
			SupportTimerHandle,
			this,
			&AVeilstoneIceBlock::ReleaseSupport,
			SupportedLifetime,
			false);
	}
}

void AVeilstoneIceBlock::ReleaseSupport()
{
	if (bHasBeenReleased)
	{
		return;
	}

	bHasBeenReleased = true;
	SetActorTickEnabled(false);
	IceMesh->SetCollisionProfileName(TEXT("BlockAll"));
	IceMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	IceMesh->SetEnableGravity(true);
	IceMesh->SetSimulatePhysics(true);
}

void AVeilstoneIceBlock::HandleIceMeshHit(
	UPrimitiveComponent* HitComponent,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComponent,
	FVector NormalImpulse,
	const FHitResult& Hit)
{
	if (!bHasBeenReleased || bCleanupStarted || !OtherActor || !OtherComponent)
	{
		return;
	}

	constexpr float GroundImpactNormalThreshold = 0.5f;
	if (OtherComponent->GetCollisionResponseToComponent(IceMesh) != ECR_Block
		|| Hit.ImpactNormal.Z < GroundImpactNormalThreshold
		|| NormalImpulse.IsNearlyZero())
	{
		return;
	}

	bCleanupStarted = true;
	if (PostImpactLifetime > 0.0f)
	{
		SetLifeSpan(PostImpactLifetime);
	}
	else
	{
		Destroy();
	}
}
