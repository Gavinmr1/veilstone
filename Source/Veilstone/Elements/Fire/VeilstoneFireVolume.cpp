// Copyright Epic Games, Inc. All Rights Reserved.

#include "Elements/Fire/VeilstoneFireVolume.h"

#include "Combat/VeilstoneDamageableTarget.h"
#include "Components/BoxComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "DrawDebugHelpers.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"

AVeilstoneFireVolume::AVeilstoneFireVolume()
{
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(SceneRoot);

	FireVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("FireVolume"));
	FireVolume->SetupAttachment(SceneRoot);
	FireVolume->SetMobility(EComponentMobility::Movable);
	FireVolume->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FireVolume->SetCollisionObjectType(ECC_WorldDynamic);
	FireVolume->SetCollisionResponseToAllChannels(ECR_Ignore);
	FireVolume->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Overlap);
	FireVolume->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Overlap);
	FireVolume->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	FireVolume->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Overlap);
	FireVolume->SetGenerateOverlapEvents(true);
	FireVolume->SetSimulatePhysics(false);
	FireVolume->OnComponentBeginOverlap.AddDynamic(this, &AVeilstoneFireVolume::HandleVolumeBeginOverlap);
	FireVolume->OnComponentEndOverlap.AddDynamic(this, &AVeilstoneFireVolume::HandleVolumeEndOverlap);
}

void AVeilstoneFireVolume::InitializeFromPortalTarget(
	const FVeilstonePortalTarget& Target,
	float PortalWidth,
	float PortalHeight)
{
	if (!Target.bIsValid)
	{
		Destroy();
		return;
	}

	FireDirection = Target.SurfaceNormal.GetSafeNormal();
	if (FireDirection.IsNearlyZero())
	{
		Destroy();
		return;
	}

	FireWidth = FMath::Max(0.0f, PortalWidth);
	FireHeight = FMath::Max(0.0f, PortalHeight);
	FireLength = FMath::Max(0.0f, FireLength);

	SetActorLocationAndRotation(Target.Location, Target.Rotation);
	FireVolume->SetBoxExtent(FVector(FireLength * 0.5f, FireWidth * 0.5f, FireHeight * 0.5f));
	FireVolume->SetRelativeLocation(FVector(FireLength * 0.5f, 0.0f, 0.0f));
	bHasStarted = true;
	FireVolume->SetCollisionEnabled(ECollisionEnabled::QueryOnly);

#if ENABLE_DRAW_DEBUG
	if (bDebugDrawFireVolume)
	{
		constexpr float DebugDuration = 10.0f;
		constexpr float ArrowHeadSize = 24.0f;
		const FVector HalfExtents(FireLength * 0.5f, FireWidth * 0.5f, FireHeight * 0.5f);
		DrawDebugBox(
			GetWorld(),
			FireVolume->GetComponentLocation(),
			HalfExtents,
			FireVolume->GetComponentQuat(),
			FColor::Red,
			false,
			DebugDuration,
			0,
			2.0f);
		DrawDebugDirectionalArrow(
			GetWorld(),
			Target.Location,
			Target.Location + FireDirection * FireLength,
			ArrowHeadSize,
			FColor::Orange,
			false,
			DebugDuration,
			0,
			3.0f);
	}
#endif

	RegisterExistingOverlaps();
	GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		RegisterExistingOverlaps();
	}));
	OnFireStarted();
}

void AVeilstoneFireVolume::OnPortalClosed()
{
	if (bHasStopped)
	{
		return;
	}

	bHasStopped = true;
	GetWorldTimerManager().ClearTimer(DamageTimerHandle);
	OverlappingDamageTargets.Reset();
	FireVolume->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	OnFireStopped();
	Destroy();
}

void AVeilstoneFireVolume::HandleVolumeBeginOverlap(
	UPrimitiveComponent* OverlappedComponent,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComponent,
	int32 OtherBodyIndex,
	bool bFromSweep,
	const FHitResult& SweepResult)
{
	if (!bHasStarted || bHasStopped || !OtherActor || OtherActor == this)
	{
		return;
	}

	RegisterEligibleOverlap(OtherActor);
}

void AVeilstoneFireVolume::HandleVolumeEndOverlap(
	UPrimitiveComponent* OverlappedComponent,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComponent,
	int32 OtherBodyIndex)
{
	if (OtherActor && !FireVolume->IsOverlappingActor(OtherActor))
	{
		OverlappingDamageTargets.Remove(OtherActor);
	}

	UpdateDamageTimerState();
}

void AVeilstoneFireVolume::RegisterEligibleOverlap(AActor* OtherActor)
{
	if (!bHasStarted || bHasStopped || !OtherActor || OtherActor == this)
	{
		return;
	}

	const bool bIsDamageableTarget = OtherActor->IsA<AVeilstoneDamageableTarget>();
	const bool bIsDamageableCharacter = bDamageCharacters && OtherActor->IsA<ACharacter>();
	if (!bIsDamageableTarget && !bIsDamageableCharacter)
	{
		return;
	}

	OverlappingDamageTargets.Add(OtherActor);
	UpdateDamageTimerState();
}

void AVeilstoneFireVolume::RegisterExistingOverlaps()
{
	if (!bHasStarted || bHasStopped || !FireVolume)
	{
		return;
	}

	FireVolume->UpdateOverlaps();

	TArray<AActor*> ExistingOverlappingActors;
	FireVolume->GetOverlappingActors(ExistingOverlappingActors);
	for (AActor* ExistingActor : ExistingOverlappingActors)
	{
		RegisterEligibleOverlap(ExistingActor);
	}
}

void AVeilstoneFireVolume::ApplyFireDamage()
{
	if (bHasStopped || !FireVolume)
	{
		GetWorldTimerManager().ClearTimer(DamageTimerHandle);
		return;
	}

	const float SafeDamageInterval = FMath::Max(0.0f, DamageInterval);
	const float DamageAmount = FMath::Max(0.0f, DamagePerSecond) * SafeDamageInterval;
	const TArray<TWeakObjectPtr<AActor>> DamageTargetsSnapshot = OverlappingDamageTargets.Array();
	for (const TWeakObjectPtr<AActor>& TargetReference : DamageTargetsSnapshot)
	{
		AActor* TargetActor = TargetReference.Get();
		if (!IsValid(TargetActor)
			|| !OverlappingDamageTargets.Contains(TargetReference)
			|| !FireVolume->IsOverlappingActor(TargetActor))
		{
			continue;
		}

		float AppliedDamage = 0.0f;
		if (AVeilstoneDamageableTarget* DamageableTarget = Cast<AVeilstoneDamageableTarget>(TargetActor))
		{
			if (DamageableTarget->IsDead())
			{
				continue;
			}

			const float PreviousHealth = DamageableTarget->GetCurrentHealth();
			AppliedDamage = FMath::Min(DamageAmount, PreviousHealth);
			DamageableTarget->ApplyVeilstoneDamage(DamageAmount, this);
		}
		else if (bDamageCharacters && TargetActor->IsA<ACharacter>())
		{
			AppliedDamage = UGameplayStatics::ApplyDamage(TargetActor, DamageAmount, nullptr, this, nullptr);
		}
		else
		{
			continue;
		}

		if (AppliedDamage > 0.0f)
		{
			OnFireDamageApplied(TargetActor, AppliedDamage);
		}
	}

	for (auto TargetIterator = OverlappingDamageTargets.CreateIterator(); TargetIterator; ++TargetIterator)
	{
		AActor* TargetActor = TargetIterator->Get();
		if (!IsValid(TargetActor) || !FireVolume->IsOverlappingActor(TargetActor))
		{
			TargetIterator.RemoveCurrent();
			continue;
		}

		const AVeilstoneDamageableTarget* DamageableTarget = Cast<AVeilstoneDamageableTarget>(TargetActor);
		const bool bIsEligibleTarget =
			(DamageableTarget && !DamageableTarget->IsDead())
			|| (bDamageCharacters && TargetActor->IsA<ACharacter>());
		if (!bIsEligibleTarget)
		{
			TargetIterator.RemoveCurrent();
		}
	}

	UpdateDamageTimerState();
}

void AVeilstoneFireVolume::UpdateDamageTimerState()
{
	const bool bShouldRunTimer =
		bHasStarted
		&& !bHasStopped
		&& DamagePerSecond > 0.0f
		&& DamageInterval > 0.0f
		&& !OverlappingDamageTargets.IsEmpty();
	if (!bShouldRunTimer)
	{
		GetWorldTimerManager().ClearTimer(DamageTimerHandle);
		return;
	}

	if (!GetWorldTimerManager().IsTimerActive(DamageTimerHandle))
	{
		GetWorldTimerManager().SetTimer(
			DamageTimerHandle,
			this,
			&AVeilstoneFireVolume::ApplyFireDamage,
			DamageInterval,
			true);
	}
}
