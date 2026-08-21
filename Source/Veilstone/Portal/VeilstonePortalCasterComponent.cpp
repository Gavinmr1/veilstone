// Copyright Epic Games, Inc. All Rights Reserved.

#include "Portal/VeilstonePortalCasterComponent.h"

#include "Components/PrimitiveComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "Math/RotationMatrix.h"
#include "Portal/VeilstonePortalPreview.h"

UVeilstonePortalCasterComponent::UVeilstonePortalCasterComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

bool UVeilstonePortalCasterComponent::FindPortalTarget(FVeilstonePortalTarget& OutTarget) const
{
	OutTarget = FVeilstonePortalTarget{};

	const APawn* OwningPawn = Cast<APawn>(GetOwner());
	UWorld* World = GetWorld();
	if (!OwningPawn || !World || CastDistance <= 0.0f)
	{
		return false;
	}

	FVector ViewLocation = FVector::ZeroVector;
	FRotator ViewRotation = FRotator::ZeroRotator;
	if (const AController* Controller = OwningPawn->GetController())
	{
		Controller->GetPlayerViewPoint(ViewLocation, ViewRotation);
	}
	else
	{
		OwningPawn->GetActorEyesViewPoint(ViewLocation, ViewRotation);
	}

	const FVector ViewForward = ViewRotation.Vector();
	const FVector TraceEnd = ViewLocation + ViewForward * CastDistance;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(FindPortalTarget), false, OwningPawn);

	FVeilstonePortalTarget PrimaryTarget;
	FHitResult PrimaryHit;
	const bool bHasPrimaryTarget = World->LineTraceSingleByChannel(
		PrimaryHit,
		ViewLocation,
		TraceEnd,
		ECC_Visibility,
		QueryParams)
		&& PrimaryHit.bBlockingHit
		&& ResolvePortalTargetFromHit(PrimaryHit, PrimaryTarget);

	if (bHasPrimaryTarget)
	{
		OutTarget = PrimaryTarget;
	}

	constexpr float PracticalFloorNormalThreshold = 0.75f;
	const bool bPrimaryIsPracticalFloor = bHasPrimaryTarget
		&& PrimaryTarget.SurfaceNormal.Z >= PracticalFloorNormalThreshold;
	const bool bShouldTryFloorFallback = bEnableSelfLiftFloorFallback
		&& SelfLiftMaxDownDistance > 0.0f
		&& ViewForward.Z <= SelfLiftLookDownThreshold
		&& !bPrimaryIsPracticalFloor;

	if (bShouldTryFloorFallback)
	{
		const FVector HorizontalViewDirection = FVector(ViewForward.X, ViewForward.Y, 0.0f).GetSafeNormal();
		const FVector FallbackStart = OwningPawn->GetActorLocation() + HorizontalViewDirection * SelfLiftForwardOffset;
		const FVector FallbackEnd = FallbackStart - FVector::UpVector * SelfLiftMaxDownDistance;

		FHitResult FallbackHit;
		if (World->LineTraceSingleByChannel(
			FallbackHit,
			FallbackStart,
			FallbackEnd,
			ECC_Visibility,
			QueryParams)
			&& FallbackHit.bBlockingHit
			&& FallbackHit.ImpactNormal.GetSafeNormal().Z >= PracticalFloorNormalThreshold)
		{
			FVeilstonePortalTarget FallbackTarget;
			if (ResolvePortalTargetFromHit(FallbackHit, FallbackTarget))
			{
				OutTarget = FallbackTarget;
			}
		}
	}

	if (!OutTarget.bIsValid)
	{
		return false;
	}

	if (bDrawDebugTarget)
	{
		constexpr float PointSize = 12.0f;
		constexpr float NormalArrowLength = 60.0f;
		constexpr float CoordinateSystemScale = 30.0f;
		DrawDebugPoint(World, OutTarget.Location, PointSize, FColor::Emerald, false, DebugDisplayDuration);
		DrawDebugDirectionalArrow(
			World,
			OutTarget.Location,
			OutTarget.Location + OutTarget.SurfaceNormal * NormalArrowLength,
			12.0f,
			FColor::Cyan,
			false,
			DebugDisplayDuration,
			0,
			2.0f);
		DrawDebugCoordinateSystem(
			World,
			OutTarget.Location,
			OutTarget.Rotation,
			CoordinateSystemScale,
			false,
			DebugDisplayDuration);
	}

	return true;
}

bool UVeilstonePortalCasterComponent::ResolvePortalTargetFromHit(
	const FHitResult& HitResult,
	FVeilstonePortalTarget& OutTarget) const
{
	OutTarget = FVeilstonePortalTarget{};

	const FVector SurfaceNormal = HitResult.ImpactNormal.GetSafeNormal();
	AActor* HitActor = HitResult.GetActor();
	const UPrimitiveComponent* HitComponent = HitResult.GetComponent();
	if (!HitResult.bBlockingHit || SurfaceNormal.IsNearlyZero() || HitResult.ImpactPoint.ContainsNaN() || !HitActor)
	{
		return false;
	}

	constexpr float HorizontalSurfaceThreshold = 0.999f;
	const FVector UpReference = FMath::Abs(FVector::DotProduct(SurfaceNormal, FVector::UpVector)) < HorizontalSurfaceThreshold
		? FVector::UpVector
		: FVector::ForwardVector;
	const FVector PortalUp = FVector::VectorPlaneProject(UpReference, SurfaceNormal).GetSafeNormal();
	if (PortalUp.IsNearlyZero())
	{
		return false;
	}

	const FVector TargetLocation = HitResult.ImpactPoint + SurfaceNormal * SurfaceOffset;
	if (TargetLocation.ContainsNaN())
	{
		return false;
	}

	const FRotator TargetRotation = FRotationMatrix::MakeFromXZ(SurfaceNormal, PortalUp).Rotator();

	OutTarget.Location = TargetLocation;
	OutTarget.SurfaceNormal = SurfaceNormal;
	OutTarget.Rotation = TargetRotation;
	OutTarget.HitActor = HitActor;
	OutTarget.HitComponentName = HitComponent ? HitComponent->GetFName() : NAME_None;
	OutTarget.bIsValid = true;

	return true;
}

AVeilstonePortalPreview* UVeilstonePortalCasterComponent::SpawnPortalPreview(
	const FVeilstonePortalTarget& Target,
	const EVeilstoneElement Element)
{
	UWorld* World = GetWorld();
	if (!Target.bIsValid || !PortalPreviewClass || !World)
	{
		return nullptr;
	}

	FActorSpawnParameters SpawnParameters;
	SpawnParameters.Owner = GetOwner();
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AVeilstonePortalPreview* Preview = World->SpawnActor<AVeilstonePortalPreview>(
		PortalPreviewClass,
		Target.Location,
		Target.Rotation,
		SpawnParameters);
	if (Preview)
	{
		Preview->InitializeFromTarget(Target, Element);
	}

	return Preview;
}
