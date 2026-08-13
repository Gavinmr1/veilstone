// Copyright Epic Games, Inc. All Rights Reserved.

#include "Combat/VeilstoneDamageableTarget.h"

#include "Components/StaticMeshComponent.h"
#include "Veilstone.h"

AVeilstoneDamageableTarget::AVeilstoneDamageableTarget()
{
	PrimaryActorTick.bCanEverTick = false;

	TargetMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TargetMesh"));
	SetRootComponent(TargetMesh);
	TargetMesh->SetCollisionProfileName(TEXT("BlockAll"));
}

void AVeilstoneDamageableTarget::BeginPlay()
{
	Super::BeginPlay();

	MaxHealth = FMath::Max(0.0f, MaxHealth);
	CurrentHealth = MaxHealth;
}

void AVeilstoneDamageableTarget::ApplyVeilstoneDamage(float DamageAmount, AActor* DamageCauser)
{
	if (DamageAmount <= 0.0f || IsDead())
	{
		return;
	}

	const float PreviousHealth = CurrentHealth;
	CurrentHealth = FMath::Clamp(CurrentHealth - DamageAmount, 0.0f, MaxHealth);
	const float AppliedDamage = PreviousHealth - CurrentHealth;
	UE_LOG(
		LogVeilstone,
		Log,
		TEXT("%s took %.1f damage from %s (%.1f health remaining)"),
		*GetNameSafe(this),
		AppliedDamage,
		*GetNameSafe(DamageCauser),
		CurrentHealth);

	if (!IsDead())
	{
		return;
	}

	UE_LOG(LogVeilstone, Log, TEXT("%s was destroyed by %s"), *GetNameSafe(this), *GetNameSafe(DamageCauser));
	if (bDestroyOnDeath)
	{
		Destroy();
	}
}
