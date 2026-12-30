// Copyright Epic Games, Inc. All Rights Reserved.

#include "Portal/VeilstonePortalCasterComponent.h"

#include "Components/PrimitiveComponent.h"
#include "DrawDebugHelpers.h"
#include "Elements/Ice/VeilstoneIceBlock.h"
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
	FHitResult Surface = PrimaryHit;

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
				Surface = FallbackHit;
			}
		}
	}

	if (!OutTarget.bIsValid)
	{
		return false;
	}

	OutTarget.ApertureResult = ResolveAperture(Surface, OutTarget);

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

EVeilstoneApertureResult UVeilstonePortalCasterComponent::ResolveAperture(
	const FHitResult& Surface, FVeilstonePortalTarget& Target) const
{
	using EResult = EVeilstoneApertureResult;
	const AVeilstonePortalPreview* Defaults = PortalPreviewClass.GetDefaultObject();
	if (!Defaults || !Surface.GetComponent() || Surface.bStartPenetrating)
	{
		return EResult::Blocked;
	}

	const FVector2D Size = Defaults->GetApertureSize();
	if (Size.X <= 0.0 || Size.Y <= 0.0)
	{
		return EResult::Blocked;
	}

	const UWorld* World = GetWorld();
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(PortalAperture), false, GetOwner());
	const FVector Normal = Target.SurfaceNormal;
	const FQuat Orientation = Target.Rotation.Quaternion();
	const FVector Extent = AVeilstoneIceBlock::GetSweepExtent(Size);
	const FCollisionShape Face = FCollisionShape::MakeBox(Extent);
	const FVector Base = Target.Location + Normal * Extent.X;
	const auto Sweep = [&](FHitResult& Hit, double From, double To)
	{
		return World->SweepSingleByChannel(Hit, Base + Normal * From, Base + Normal * To,
			Orientation, ECC_Visibility, Face, Params);
	};

	// Flat placements need only one short sweep. Never step over an obstacle ahead of the face.
	FHitResult Initial;
	if (!Sweep(Initial, 0.0, 1.0))
	{
		return EResult::Clear;
	}
	const auto IsSource = [&Surface](const FHitResult& Hit)
	{
		return Hit.GetComponent() == Surface.GetComponent() && Hit.Item == Surface.Item;
	};
	const double Limit = FMath::Clamp(MaxApertureAdjustment, 0.0f, 20.0f);
	if (!Initial.bStartPenetrating || !IsSource(Initial) || Limit <= 0.0)
	{
		return EResult::Blocked;
	}

	// Estimate relief in the opening's local plane. Missing samples at an edge are fine.
	const double Margin = FMath::Clamp(ApertureClearanceMargin, 0.0f, 5.0f);
	double Relief = 0.0;
	for (int32 Y = -1; Y <= 1; ++Y)
	{
		for (int32 Z = -1; Z <= 1; ++Z)
		{
			const FVector Point = Target.Location + Orientation.RotateVector(FVector(0, Y * Extent.Y, Z * Extent.Z));
			FHitResult Sample;
			if (World->LineTraceSingleByChannel(Sample, Point + Normal * Limit, Point - Normal * SurfaceOffset,
				ECC_Visibility, Params) && IsSource(Sample))
			{
				Relief = FMath::Max(Relief, FVector::DotProduct(Sample.ImpactPoint - Point, Normal));
			}
		}
	}

	// Use Ice's outward direction throughout. Back-facing triangle sweeps can disagree
	// with an outward cast on a two-sided mesh. Never advance past a new contact.
	double Low = 0.0;
	double High = FMath::Min(Relief + Margin, Limit);
	if (High <= 0.0)
	{
		High = Limit;
	}
	for (int32 Attempt = 0; Attempt < 2; ++Attempt)
	{
		FHitResult Probe;
		if (!Sweep(Probe, High, High + 1.0))
		{
			break;
		}
		if (!Probe.bStartPenetrating || !IsSource(Probe) || High >= Limit)
		{
			return EResult::Blocked;
		}
		Low = High;
		High = Limit;
	}

	// Refine the first clear plane to within 0.32 cm at the largest allowed range.
	for (int32 Step = 0; Step < 6; ++Step)
	{
		const double Mid = (Low + High) * 0.5;
		FHitResult Probe;
		if (!Sweep(Probe, Mid, Mid + 1.0))
		{
			High = Mid;
		}
		else if (Probe.bStartPenetrating && IsSource(Probe))
		{
			Low = Mid;
		}
		else
		{
			return EResult::Blocked;
		}
	}

	const double Adjustment = High + Margin;
	FHitResult Final;
	if (Adjustment <= 0.0 || Adjustment > Limit || Sweep(Final, Adjustment, Adjustment + 1.0))
	{
		return EResult::Blocked;
	}

	// Inspect all starting overlaps as well as the first new blocking contact.
	TArray<FHitResult> Path;
	World->SweepMultiByChannel(Path, Base, Base + Normal * Adjustment, Orientation, ECC_Visibility, Face, Params);
	for (const FHitResult& Hit : Path)
	{
		if (Hit.bBlockingHit && (!Hit.bStartPenetrating || !IsSource(Hit)))
		{
			return EResult::Blocked;
		}
	}
	Target.Location += Normal * Adjustment;
	return EResult::Adjusted;
}

AVeilstonePortalPreview* UVeilstonePortalCasterComponent::SpawnPortalPreview(
	const FVeilstonePortalTarget& Target,
	const EVeilstoneElement Element)
{
	UWorld* World = GetWorld();
	if (!Target.bIsValid || !PortalPreviewClass || !World
		|| (Element == EVeilstoneElement::Ice && Target.ApertureResult == EVeilstoneApertureResult::Blocked))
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
