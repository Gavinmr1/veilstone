// Copyright Epic Games, Inc. All Rights Reserved.

#include "Elements/Ice/VeilstoneIceBlock.h"

#include "Combat/VeilstoneDamageableTarget.h"
#include "Components/StaticMeshComponent.h"
#include "Elements/Water/VeilstoneWaterFlow.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Veilstone.h"

AVeilstoneIceBlock::AVeilstoneIceBlock()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	MeltWaterClass = AVeilstoneWaterFlow::StaticClass();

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

void AVeilstoneIceBlock::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(CleanupTimerHandle);
	Super::EndPlay(EndPlayReason);
}

void AVeilstoneIceBlock::ApplyFireContact(const FVector& ContactLocation, float Duration)
{
	if (MeltState == EVeilstoneIceMeltState::Melted || ContactLocation.ContainsNaN()
		|| !FMath::IsFinite(Duration) || Duration <= 0.0f
		|| !FMath::IsFinite(FireMeltRate) || FireMeltRate <= 0.0f
		|| !FMath::IsFinite(MeltThreshold) || MeltThreshold <= 0.0f)
	{
		return;
	}

	// Partial melting persists between Fire contacts, including across portal release.
	MeltProgress = FMath::Min(MeltThreshold, MeltProgress + FireMeltRate * Duration);
	if (MeltState == EVeilstoneIceMeltState::Solid)
	{
		MeltState = EVeilstoneIceMeltState::Melting;
		OnIceMeltingStarted(ContactLocation);
	}
	if (IsValid(this) && MeltState == EVeilstoneIceMeltState::Melting && MeltProgress >= MeltThreshold)
	{
		CompleteMelt(ContactLocation);
	}
}

void AVeilstoneIceBlock::CompleteMelt(const FVector& ContactLocation)
{
	// Commit the terminal state before collision changes or presentation can invoke callbacks.
	MeltState = EVeilstoneIceMeltState::Melted;
	bIsGrowing = false;
	bEnableImpactDamage = false;
	LastDamageTimeByActor.Reset();
	SetActorTickEnabled(false);
	GetWorldTimerManager().ClearTimer(CleanupTimerHandle);

	const double VolumeCm3 = static_cast<double>(IceWidth) * IceHeight * CurrentLength;
	IceMesh->SetNotifyRigidBodyCollision(false);
	IceMesh->SetSimulatePhysics(false);
	IceMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (!IsValid(this))
	{
		return;
	}
	SetActorHiddenInGame(true);

	UClass* WaterClass = MeltWaterClass ? MeltWaterClass.Get() : AVeilstoneWaterFlow::StaticClass();
	AVeilstoneWaterFlow* Water = GetWorld()->SpawnActor<AVeilstoneWaterFlow>(
		WaterClass, ContactLocation, FRotator::ZeroRotator);
	if (IsValid(Water))
	{
		Water->InitializeFromReactionSource(ContactLocation, IceWidth, IceHeight, VolumeCm3);
	}
	if (IsValid(this))
	{
		OnIceMelted(ContactLocation);
	}
	if (IsValid(this))
	{
		Destroy();
	}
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
	if (!Target.bIsValid || MeltState == EVeilstoneIceMeltState::Melted)
	{
		return;
	}

	PortalSurfaceNormal = Target.SurfaceNormal.GetSafeNormal();
	PortalLocation = Target.Location;
	SurfaceType = ClassifySurface(PortalSurfaceNormal);
	GrowthElapsedTime = 0.0f;
	bHasBeenReleased = false;
	bCleanupStarted = false;
	LastDamageTimeByActor.Reset();
	OwningCharacter.Reset();
	if (const AActor* PortalPreview = GetOwner())
	{
		OwningCharacter = PortalPreview->GetOwner();
	}

	IceMesh->SetSimulatePhysics(false);
	IceMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	IceMesh->SetEnableGravity(true);
	SetActorLocationAndRotation(PortalLocation, Target.Rotation);

	ResolvedFinalLength = ResolveMaximumLength(Target);
	// A moving blocker can enter after targeting but before the element spawns.
	if (ResolvedFinalLength < 1.0f)
	{
		Destroy();
		return;
	}
	UpdateGrowthGeometry(0.0f);
	if (!bGrowthStartedEventFired)
	{
		bGrowthStartedEventFired = true;
		OnIceGrowthStarted();
	}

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

void AVeilstoneIceBlock::OnPortalClosed()
{
	if (bHasBeenReleased || MeltState == EVeilstoneIceMeltState::Melted)
	{
		return;
	}

	if (bIsGrowing)
	{
		CompleteGrowth();
	}

	bHasBeenReleased = true;
	SetActorTickEnabled(false);
	IceMesh->SetCollisionProfileName(TEXT("BlockAll"));
	IceMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	IceMesh->SetEnableGravity(true);
	IceMesh->SetSimulatePhysics(true);
	OnIceReleased();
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
	const FVector TraceHalfExtents = GetSweepExtent(FVector2D(IceWidth, IceHeight), TraceHalfThickness);

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(IceObstacleSweep), false);
	QueryParams.AddIgnoredActor(this);
	if (const AActor* PortalPreview = GetOwner())
	{
		QueryParams.AddIgnoredActor(PortalPreview);
		if (const AActor* IgnoredOwningCharacter = PortalPreview->GetOwner())
		{
			QueryParams.AddIgnoredActor(IgnoredOwningCharacter);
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

	if (HitResult.bStartPenetrating)
	{
		return 0.0f;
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

	CurrentLength = FMath::Clamp(Length, 0.0f, ResolvedFinalLength);
	constexpr float MinimumRenderedLength = 0.1f;
	SetActorScale3D(FVector(
		FMath::Max(CurrentLength, MinimumRenderedLength) / MeshSize.X,
		FMath::Max(0.0f, IceWidth) / MeshSize.Y,
		FMath::Max(0.0f, IceHeight) / MeshSize.Z));
	SetActorLocation(PortalLocation + PortalSurfaceNormal * (CurrentLength * 0.5f));
}

void AVeilstoneIceBlock::CompleteGrowth()
{
	if (bGrowthCompletedEventFired)
	{
		return;
	}

	bIsGrowing = false;
	UpdateGrowthGeometry(ResolvedFinalLength);
	SetActorTickEnabled(false);
	IceMesh->SetCollisionProfileName(TEXT("BlockAll"));
	IceMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	IceMesh->SetSimulatePhysics(false);
	bGrowthCompletedEventFired = true;
	OnIceGrowthCompleted();
}

void AVeilstoneIceBlock::HandleIceMeshHit(
	UPrimitiveComponent* HitComponent,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComponent,
	FVector NormalImpulse,
	const FHitResult& Hit)
{
	if (MeltState == EVeilstoneIceMeltState::Melted
		|| !bHasBeenReleased || bCleanupStarted || !OtherActor || !OtherComponent || OtherActor == this)
	{
		return;
	}

	if (bEnableImpactDamage
		&& OtherActor != OwningCharacter.Get()
		&& !OtherActor->IsA<AVeilstoneIceBlock>())
	{
		if (AVeilstoneDamageableTarget* DamageableTarget = Cast<AVeilstoneDamageableTarget>(OtherActor))
		{
			const FVector ImpactVelocity = IceMesh->GetPhysicsLinearVelocity();
			const float ImpactSpeed = ImpactVelocity.Size();
			const float ClampedMinimumSpeed = FMath::Max(0.0f, FMath::Min(MinimumDamageSpeed, MaximumDamageSpeed));
			const float ClampedMaximumSpeed = FMath::Max(ClampedMinimumSpeed, FMath::Max(MinimumDamageSpeed, MaximumDamageSpeed));
			if (ImpactSpeed >= ClampedMinimumSpeed && !DamageableTarget->IsDead())
			{
				constexpr float RepeatedImpactCooldown = 0.25f;
				const float CurrentTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
				for (auto DamageTimeIterator = LastDamageTimeByActor.CreateIterator(); DamageTimeIterator; ++DamageTimeIterator)
				{
					if (!DamageTimeIterator.Key().IsValid())
					{
						DamageTimeIterator.RemoveCurrent();
					}
				}

				const TWeakObjectPtr<AActor> TargetKey(OtherActor);
				const float* LastDamageTime = LastDamageTimeByActor.Find(TargetKey);
				if (!LastDamageTime || CurrentTime - *LastDamageTime >= RepeatedImpactCooldown)
				{
					const float SpeedAlpha = ClampedMaximumSpeed > ClampedMinimumSpeed
						? FMath::Clamp(
							(ImpactSpeed - ClampedMinimumSpeed) / (ClampedMaximumSpeed - ClampedMinimumSpeed),
							0.0f,
							1.0f)
						: 1.0f;
					const float MinimumDamage = FMath::Max(0.0f, FMath::Min(MinimumImpactDamage, MaximumImpactDamage));
					const float MaximumDamage = FMath::Max(MinimumDamage, FMath::Max(MinimumImpactDamage, MaximumImpactDamage));
					const float BaseDamage = FMath::Clamp(
						FMath::Lerp(MinimumDamage, MaximumDamage, SpeedAlpha),
						MinimumDamage,
						MaximumDamage);

					float CrushMultiplier = 1.0f;
					const float DownwardSpeed = -ImpactVelocity.Z;
					const float ClampedCrushThreshold = FMath::Max(0.0f, CrushDownwardSpeedThreshold);
					const float MinimumCrushMultiplier = FMath::Max(
						1.0f,
						FMath::Min(CrushDamageMultiplier, MaximumCrushDamageMultiplier));
					const float MaximumCrushMultiplier = FMath::Max(
						MinimumCrushMultiplier,
						FMath::Max(CrushDamageMultiplier, MaximumCrushDamageMultiplier));
					const bool bApplyCrushBonus = bEnableCrushBonus
						&& ImpactVelocity.Z < 0.0f
						&& DownwardSpeed >= ClampedCrushThreshold;
					if (bApplyCrushBonus)
					{
						const float MaximumCrushSpeed = FMath::Max(ClampedCrushThreshold, ClampedMaximumSpeed);
						const float CrushAlpha = MaximumCrushSpeed > ClampedCrushThreshold
							? FMath::Clamp(
								(DownwardSpeed - ClampedCrushThreshold) / (MaximumCrushSpeed - ClampedCrushThreshold),
								0.0f,
								1.0f)
							: 1.0f;
						CrushMultiplier = FMath::Lerp(MinimumCrushMultiplier, MaximumCrushMultiplier, CrushAlpha);
					}

					const float FinalDamage = FMath::Clamp(
						BaseDamage * CrushMultiplier,
						0.0f,
						BaseDamage * MaximumCrushMultiplier);
					if (FinalDamage > 0.0f)
					{
						LastDamageTimeByActor.Add(TargetKey, CurrentTime);
						UE_LOG(
							LogVeilstone,
							Log,
							TEXT("Ice impact damage: Target=%s Base=%.1f Final=%.1f Crush=%s"),
							*GetNameSafe(DamageableTarget),
							BaseDamage,
							FinalDamage,
							bApplyCrushBonus && CrushMultiplier > 1.0f ? TEXT("true") : TEXT("false"));
						DamageableTarget->ApplyVeilstoneDamage(FinalDamage, this);
						if (!IsValid(this) || MeltState == EVeilstoneIceMeltState::Melted || !IsValid(DamageableTarget))
						{
							return;
						}
						OnIceImpactDamage(
							DamageableTarget,
							BaseDamage,
							FinalDamage,
							bApplyCrushBonus && CrushMultiplier > 1.0f);
					}
				}
			}
		}
	}

	constexpr float GroundImpactNormalThreshold = 0.5f;
	if (!IsValid(this) || MeltState == EVeilstoneIceMeltState::Melted || !IsValid(OtherComponent)
		|| OtherComponent->GetCollisionResponseToComponent(IceMesh) != ECR_Block
		|| Hit.ImpactNormal.Z < GroundImpactNormalThreshold
		|| NormalImpulse.IsNearlyZero())
	{
		return;
	}

	BeginCleanup();
}

void AVeilstoneIceBlock::BeginCleanup()
{
	if (bCleanupStarted)
	{
		return;
	}

	bCleanupStarted = true;
	bEnableImpactDamage = false;
	OnIceCleanupStarted();

	if (CleanupDuration > 0.0f)
	{
		GetWorldTimerManager().SetTimer(
			CleanupTimerHandle,
			this,
			&AVeilstoneIceBlock::FinishCleanup,
			CleanupDuration,
			false);
	}
	else
	{
		FinishCleanup();
	}
}

void AVeilstoneIceBlock::FinishCleanup()
{
	Destroy();
}
