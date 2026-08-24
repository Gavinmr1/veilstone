// Copyright Epic Games, Inc. All Rights Reserved.

#include "Elements/VeilstoneElementCrystalPickup.h"

#include "Components/SceneComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "VeilstoneCharacter.h"

AVeilstoneElementCrystalPickup::AVeilstoneElementCrystalPickup()
{
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	CrystalMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CrystalMesh"));
	CrystalMesh->SetupAttachment(SceneRoot);
	CrystalMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CrystalMesh->SetGenerateOverlapEvents(false);
	CrystalMesh->SetSimulatePhysics(false);

	PickupSphere = CreateDefaultSubobject<USphereComponent>(TEXT("PickupSphere"));
	PickupSphere->SetupAttachment(SceneRoot);
	PickupSphere->InitSphereRadius(75.0f);
	PickupSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	PickupSphere->SetCollisionObjectType(ECC_WorldDynamic);
	PickupSphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	PickupSphere->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	PickupSphere->SetGenerateOverlapEvents(true);
	PickupSphere->SetSimulatePhysics(false);
	PickupSphere->OnComponentBeginOverlap.AddDynamic(
		this,
		&AVeilstoneElementCrystalPickup::HandlePickupBeginOverlap);
}

void AVeilstoneElementCrystalPickup::HandlePickupBeginOverlap(
	UPrimitiveComponent* OverlappedComponent,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComponent,
	int32 OtherBodyIndex,
	bool bFromSweep,
	const FHitResult& SweepResult)
{
	AVeilstoneCharacter* Character = Cast<AVeilstoneCharacter>(OtherActor);
	if (!Character || !Character->UnlockElement(Element))
	{
		return;
	}

	PickupSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	OnCrystalCollected(Character);
	Destroy();
}
