// Copyright Epic Games, Inc. All Rights Reserved.

#include "Portal/VeilstonePortalPreview.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Elements/Fire/VeilstoneFireVolume.h"
#include "Elements/Ice/VeilstoneIceBlock.h"
#include "Elements/Magma/VeilstoneMagmaFlow.h"
#include "Elements/Water/VeilstoneWaterFlow.h"
#include "Elements/Wind/VeilstoneWindVolume.h"
#include "Engine/World.h"
#include "Portal/VeilstonePortalCasterComponent.h"

AVeilstonePortalPreview::AVeilstonePortalPreview()
{
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(SceneRoot);

	PortalMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PortalMesh"));
	PortalMesh->SetupAttachment(SceneRoot);
	PortalMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PortalMesh->SetSimulatePhysics(false);
	PortalMesh->SetCastShadow(false);
	PortalMesh->SetVisibility(true);
	PortalMesh->SetHiddenInGame(false);

	WindVolumeClass = AVeilstoneWindVolume::StaticClass();
	FireVolumeClass = AVeilstoneFireVolume::StaticClass();
	MagmaFlowClass = AVeilstoneMagmaFlow::StaticClass();
	WaterFlowClass = AVeilstoneWaterFlow::StaticClass();
}

void AVeilstonePortalPreview::BeginPlay()
{
	Super::BeginPlay();

	SetActorScale3D(PreviewScale);
	PortalState = EVeilstonePortalState::Active;
	OnPortalOpened();

	if (PortalLifetime > 0.0f)
	{
		const float ClampedWarningDuration = FMath::Max(0.0f, ClosingWarningDuration);
		if (PortalLifetime > ClampedWarningDuration)
		{
			GetWorldTimerManager().SetTimer(
				ClosingWarningTimerHandle,
				this,
				&AVeilstonePortalPreview::BeginClosingWarning,
				PortalLifetime - ClampedWarningDuration,
				false);
		}

		GetWorldTimerManager().SetTimer(
			PortalLifetimeTimerHandle,
			this,
			&AVeilstonePortalPreview::ClosePortal,
			PortalLifetime,
			false);
	}
}

void AVeilstonePortalPreview::BeginClosingWarning()
{
	if (bHasClosed || PortalState == EVeilstonePortalState::Closing)
	{
		return;
	}

	PortalState = EVeilstonePortalState::Closing;
	OnPortalClosing();
}

void AVeilstonePortalPreview::InitializeFromTarget(
	const FVeilstonePortalTarget& Target,
	const EVeilstoneElement Element)
{
	if (!Target.bIsValid)
	{
		return;
	}

	StoredPortalTarget = Target;
	PortalElement = Element;
	SetActorLocationAndRotation(Target.Location, Target.Rotation);
}

AVeilstoneIceBlock* AVeilstonePortalPreview::SpawnIceBlock()
{
	UWorld* World = GetWorld();
	if (!StoredPortalTarget.bIsValid || StoredPortalTarget.ApertureResult == EVeilstoneApertureResult::Blocked
		|| !IceBlockClass || !World)
	{
		return nullptr;
	}

	FActorSpawnParameters SpawnParameters;
	SpawnParameters.Owner = this;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AVeilstoneIceBlock* IceBlock = World->SpawnActor<AVeilstoneIceBlock>(
		IceBlockClass,
		StoredPortalTarget.Location,
		StoredPortalTarget.Rotation,
		SpawnParameters);
	if (IceBlock)
	{
		SpawnedIceBlock = IceBlock;
		IceBlock->SetPortalDimensions(PortalWidth, PortalHeight);
		IceBlock->InitializeFromPortalTarget(StoredPortalTarget);
	}

	return IsValid(IceBlock) ? IceBlock : nullptr;
}

AVeilstoneWindVolume* AVeilstonePortalPreview::SpawnWindVolume()
{
	UWorld* World = GetWorld();
	if (!StoredPortalTarget.bIsValid || !WindVolumeClass || !World)
	{
		return nullptr;
	}

	FActorSpawnParameters SpawnParameters;
	SpawnParameters.Owner = this;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AVeilstoneWindVolume* Wind = World->SpawnActor<AVeilstoneWindVolume>(
		WindVolumeClass,
		StoredPortalTarget.Location,
		StoredPortalTarget.Rotation,
		SpawnParameters);
	if (Wind)
	{
		SpawnedWindVolume = Wind;
		Wind->InitializeFromPortalTarget(StoredPortalTarget, PortalWidth, PortalHeight);
	}

	return Wind;
}

AVeilstoneFireVolume* AVeilstonePortalPreview::SpawnFireVolume()
{
	UWorld* World = GetWorld();
	if (!StoredPortalTarget.bIsValid || !FireVolumeClass || !World)
	{
		return nullptr;
	}

	FActorSpawnParameters SpawnParameters;
	SpawnParameters.Owner = this;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AVeilstoneFireVolume* Fire = World->SpawnActor<AVeilstoneFireVolume>(
		FireVolumeClass,
		StoredPortalTarget.Location,
		StoredPortalTarget.Rotation,
		SpawnParameters);
	if (Fire)
	{
		SpawnedFireVolume = Fire;
		Fire->InitializeFromPortalTarget(StoredPortalTarget, PortalWidth, PortalHeight);
	}

	return Fire;
}

AVeilstoneMagmaFlow* AVeilstonePortalPreview::SpawnMagmaFlow()
{
	UWorld* World = GetWorld();
	if (!StoredPortalTarget.bIsValid || !MagmaFlowClass || !World)
	{
		return nullptr;
	}

	FActorSpawnParameters SpawnParameters;
	SpawnParameters.Owner = this;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AVeilstoneMagmaFlow* Magma = World->SpawnActor<AVeilstoneMagmaFlow>(
		MagmaFlowClass,
		StoredPortalTarget.Location,
		StoredPortalTarget.Rotation,
		SpawnParameters);
	if (Magma)
	{
		SpawnedMagmaFlow = Magma;
		Magma->InitializeFromPortalTarget(StoredPortalTarget, PortalWidth, PortalHeight);
	}

	return Magma;
}

AVeilstoneWaterFlow* AVeilstonePortalPreview::SpawnWaterFlow()
{
	UWorld* World = GetWorld();
	if (!StoredPortalTarget.bIsValid || !WaterFlowClass || !World)
	{
		return nullptr;
	}

	FActorSpawnParameters SpawnParameters;
	SpawnParameters.Owner = this;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AVeilstoneWaterFlow* Water = World->SpawnActor<AVeilstoneWaterFlow>(
		WaterFlowClass,
		StoredPortalTarget.Location,
		StoredPortalTarget.Rotation,
		SpawnParameters);
	if (Water)
	{
		SpawnedWaterFlow = Water;
		Water->InitializeFromPortalTarget(StoredPortalTarget, PortalWidth, PortalHeight);
	}

	return Water;
}

bool AVeilstonePortalPreview::SpawnSelectedElement()
{
	switch (PortalElement)
	{
	case EVeilstoneElement::Water:
		return IsValid(SpawnWaterFlow());

	case EVeilstoneElement::Magma:
		return IsValid(SpawnMagmaFlow());

	case EVeilstoneElement::Fire:
		return IsValid(SpawnFireVolume());

	case EVeilstoneElement::Wind:
		return IsValid(SpawnWindVolume());

	case EVeilstoneElement::Ice:
	default:
		return IsValid(SpawnIceBlock());
	}
}

void AVeilstonePortalPreview::ClosePortal()
{
	if (bHasClosed)
	{
		return;
	}

	bHasClosed = true;
	GetWorldTimerManager().ClearTimer(PortalLifetimeTimerHandle);
	GetWorldTimerManager().ClearTimer(ClosingWarningTimerHandle);

	if (AVeilstoneIceBlock* IceBlock = SpawnedIceBlock.Get())
	{
		IceBlock->OnPortalClosed();
	}

	if (AVeilstoneWindVolume* Wind = SpawnedWindVolume.Get())
	{
		Wind->OnPortalClosed();
	}

	if (AVeilstoneFireVolume* Fire = SpawnedFireVolume.Get())
	{
		Fire->OnPortalClosed();
	}

	if (AVeilstoneMagmaFlow* Magma = SpawnedMagmaFlow.Get())
	{
		Magma->OnPortalClosed();
	}

	if (AVeilstoneWaterFlow* Water = SpawnedWaterFlow.Get())
	{
		Water->OnPortalClosed();
	}

	PortalState = EVeilstonePortalState::Closed;
	OnPortalClosed();
	Destroy();
}
