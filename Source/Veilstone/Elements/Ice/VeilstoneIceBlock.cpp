// Copyright Epic Games, Inc. All Rights Reserved.

#include "Elements/Ice/VeilstoneIceBlock.h"

#include "Components/StaticMeshComponent.h"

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
}

void AVeilstoneIceBlock::BeginPlay()
{
	Super::BeginPlay();

	SetActorScale3D(IceScale);
}

void AVeilstoneIceBlock::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!bIsEmerging)
	{
		SetActorTickEnabled(false);
		return;
	}

	EmergenceElapsedTime += DeltaSeconds;
	const float Alpha = FMath::Clamp(EmergenceElapsedTime / EmergenceDuration, 0.0f, 1.0f);
	const float SmoothedAlpha = FMath::InterpEaseInOut(0.0f, 1.0f, Alpha, 2.0f);
	SetActorLocation(FMath::Lerp(EmergenceStartLocation, EmergenceEndLocation, SmoothedAlpha));

	if (Alpha >= 1.0f)
	{
		CompleteEmergence();
	}
}

void AVeilstoneIceBlock::InitializeFromPortalTarget(const FVeilstonePortalTarget& Target)
{
	if (!Target.bIsValid)
	{
		return;
	}

	PortalSurfaceNormal = Target.SurfaceNormal;
	EmergenceStartLocation = Target.Location;
	EmergenceEndLocation = Target.Location + PortalSurfaceNormal * EmergenceDistance;
	EmergenceElapsedTime = 0.0f;

	IceMesh->SetSimulatePhysics(false);
	IceMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetActorScale3D(IceScale);
	SetActorLocationAndRotation(EmergenceStartLocation, Target.Rotation);

	if (EmergenceDuration <= 0.0f || PortalSurfaceNormal.IsNearlyZero() || FMath::IsNearlyZero(EmergenceDistance))
	{
		CompleteEmergence();
		return;
	}

	bIsEmerging = true;
	SetActorTickEnabled(true);
}

void AVeilstoneIceBlock::CompleteEmergence()
{
	bIsEmerging = false;
	SetActorLocation(EmergenceEndLocation);
	SetActorTickEnabled(false);
	IceMesh->SetCollisionProfileName(TEXT("BlockAll"));
	IceMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	IceMesh->SetSimulatePhysics(bSimulatePhysicsAfterEmergence);
}
