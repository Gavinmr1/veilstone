// Copyright Epic Games, Inc. All Rights Reserved.

#include "Portal/VeilstonePortalPreview.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Elements/Ice/VeilstoneIceBlock.h"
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

void AVeilstonePortalPreview::InitializeFromTarget(const FVeilstonePortalTarget& Target)
{
	if (!Target.bIsValid)
	{
		return;
	}

	StoredPortalTarget = Target;
	SetActorLocationAndRotation(Target.Location, Target.Rotation);
}

AVeilstoneIceBlock* AVeilstonePortalPreview::SpawnIceBlock()
{
	UWorld* World = GetWorld();
	if (!StoredPortalTarget.bIsValid || !IceBlockClass || !World)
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

	return IceBlock;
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

	PortalState = EVeilstonePortalState::Closed;
	OnPortalClosed();
	Destroy();
}
