// Copyright Epic Games, Inc. All Rights Reserved.

#include "Portal/VeilstonePortalPreview.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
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

	if (PreviewLifetime > 0.0f)
	{
		SetLifeSpan(PreviewLifetime);
	}
}

void AVeilstonePortalPreview::InitializeFromTarget(const FVeilstonePortalTarget& Target)
{
	if (!Target.bIsValid)
	{
		return;
	}

	SetActorLocationAndRotation(Target.Location, Target.Rotation);
}
