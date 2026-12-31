// Copyright Epic Games, Inc. All Rights Reserved.

#include "Elements/VeilstoneElementCrystalPickup.h"

#include "Components/SceneComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "VeilstoneCharacter.h"

AVeilstoneElementCrystalPickup::AVeilstoneElementCrystalPickup()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bAllowTickOnDedicatedServer = false;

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

void AVeilstoneElementCrystalPickup::BeginPlay()
{
	Super::BeginPlay();
	RestPose = CrystalMesh->GetRelativeTransform();
	HoverTime = GetActorLocation().X * .01f;
}

void AVeilstoneElementCrystalPickup::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	HoverTime += DeltaSeconds;
	if (CrystalMesh->WasRecentlyRendered(.25f))
	{
		const FVector Bob(0, 0, 3.f * FMath::Sin(1.7f * HoverTime));
		const FQuat Spin(FVector::UpVector, .42f * HoverTime);
		CrystalMesh->SetRelativeLocationAndRotation(RestPose.GetLocation() + Bob, Spin * RestPose.GetRotation());
	}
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
