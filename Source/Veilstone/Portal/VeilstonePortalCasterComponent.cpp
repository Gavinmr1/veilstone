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

	const FVector TraceEnd = ViewLocation + ViewRotation.Vector() * CastDistance;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(FindPortalTarget), false, OwningPawn);

	FHitResult HitResult;
	if (!World->LineTraceSingleByChannel(HitResult, ViewLocation, TraceEnd, ECC_Visibility, QueryParams)
		|| !HitResult.bBlockingHit)
	{
		return false;
	}

	const FVector SurfaceNormal = HitResult.ImpactNormal.GetSafeNormal();
	AActor* HitActor = HitResult.GetActor();
	const UPrimitiveComponent* HitComponent = HitResult.GetComponent();
	if (SurfaceNormal.IsNearlyZero() || HitResult.ImpactPoint.ContainsNaN() || !HitActor)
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

AVeilstonePortalPreview* UVeilstonePortalCasterComponent::SpawnPortalPreview(const FVeilstonePortalTarget& Target)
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
		Preview->InitializeFromTarget(Target);
	}

	return Preview;
}
