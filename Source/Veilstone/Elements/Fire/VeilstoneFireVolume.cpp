// Copyright Epic Games, Inc. All Rights Reserved.

#include "Elements/Fire/VeilstoneFireVolume.h"

#include "Combat/VeilstoneDamageableTarget.h"
#include "Components/BoxComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "DrawDebugHelpers.h"
#include "Elements/Flow/VeilstoneElementFlowSubsystem.h"
#include "Elements/Ice/VeilstoneIceBlock.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	constexpr float HeatInterval = 0.1f;
}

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

void AVeilstoneFireVolume::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(DamageTimerHandle);
	GetWorldTimerManager().ClearTimer(ReigniteTimerHandle);
	GetWorldTimerManager().ClearTimer(HeatTimerHandle);
	OverlappingDamageTargets.Reset();
	UnregisterActiveInteraction();

	Super::EndPlay(EndPlayReason);
}

void AVeilstoneFireVolume::InitializeFromPortalTarget(
	const FVeilstonePortalTarget& Target,
	float PortalWidth,
	float PortalHeight)
{
	if (!Target.bIsValid || bHasStarted)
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
	FireState = EVeilstoneFireState::Active;
	AccumulatedWaterSuppression = 0.0f;
	LastMeaningfulWaterContactTime = -1.0;
	FireVolume->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	RegisterActiveInteraction();
	StartHeatTimer();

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
	if (FireState == EVeilstoneFireState::Stopped)
	{
		return;
	}

	FireState = EVeilstoneFireState::Stopped;
	GetWorldTimerManager().ClearTimer(HeatTimerHandle);
	GetWorldTimerManager().ClearTimer(DamageTimerHandle);
	GetWorldTimerManager().ClearTimer(ReigniteTimerHandle);
	OverlappingDamageTargets.Reset();
	FireVolume->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	UnregisterActiveInteraction();
	OnFireStopped();
	if (IsValid(this))
	{
		Destroy();
	}
}

bool AVeilstoneFireVolume::EvaluateWaterContact(
	const FVector WaterLocation,
	const float WaterSampleRadius,
	float& OutProximityWeight,
	FVector& OutContactLocation) const
{
	OutProximityWeight = 0.0f;
	OutContactLocation = FVector::ZeroVector;
	if (!bHasStarted
		|| FireState == EVeilstoneFireState::Stopped
		|| !FireVolume
		|| FireVolume->GetCollisionEnabled() == ECollisionEnabled::NoCollision
		|| WaterLocation.ContainsNaN()
		|| !FMath::IsFinite(WaterSampleRadius)
		|| WaterSampleRadius < 0.0f)
	{
		return false;
	}

	const FTransform VolumeTransform = FireVolume->GetComponentTransform();
	const FVector LocalLocation = VolumeTransform.InverseTransformPosition(WaterLocation);
	const FVector HalfExtents = FireVolume->GetUnscaledBoxExtent();
	const FVector ClosestLocalLocation(
		FMath::Clamp(LocalLocation.X, -HalfExtents.X, HalfExtents.X),
		FMath::Clamp(LocalLocation.Y, -HalfExtents.Y, HalfExtents.Y),
		FMath::Clamp(LocalLocation.Z, -HalfExtents.Z, HalfExtents.Z));
	const bool bInsideVolume =
		FMath::Abs(LocalLocation.X) <= HalfExtents.X
		&& FMath::Abs(LocalLocation.Y) <= HalfExtents.Y
		&& FMath::Abs(LocalLocation.Z) <= HalfExtents.Z;
	const FVector ClosestWorldLocation = VolumeTransform.TransformPosition(ClosestLocalLocation);
	const float DistanceToVolume = FVector::Distance(WaterLocation, ClosestWorldLocation);
	if (!bInsideVolume
		&& (WaterSampleRadius <= KINDA_SMALL_NUMBER || DistanceToVolume > WaterSampleRadius))
	{
		return false;
	}

	OutProximityWeight = bInsideVolume
		? 1.0f
		: 1.0f - FMath::Clamp(DistanceToVolume / WaterSampleRadius, 0.0f, 1.0f);
	OutContactLocation = bInsideVolume ? WaterLocation : ClosestWorldLocation;
	return OutProximityWeight > KINDA_SMALL_NUMBER && !OutContactLocation.ContainsNaN();
}

void AVeilstoneFireVolume::ApplyWaterSuppression(
	const float ContactStrength,
	const FVector ContactLocation,
	const float ContactDuration)
{
	UWorld* World = GetWorld();
	if (!World
		|| !bHasStarted
		|| FireState == EVeilstoneFireState::Stopped
		|| !FMath::IsFinite(ContactStrength)
		|| !FMath::IsFinite(ContactDuration)
		|| ContactLocation.ContainsNaN()
		|| ContactDuration <= 0.0f)
	{
		return;
	}

	const float SafeContactStrength = FMath::Clamp(ContactStrength, 0.0f, 1.0f);
	if (SafeContactStrength < FMath::Clamp(MinimumMeaningfulWaterContactStrength, 0.0f, 1.0f))
	{
		return;
	}

	const double CurrentTime = World->GetTimeSeconds();
	const double TimeSincePreviousContact = LastMeaningfulWaterContactTime >= 0.0
		? CurrentTime - LastMeaningfulWaterContactTime
		: TNumericLimits<double>::Max();
	if (FireState == EVeilstoneFireState::Active
		&& TimeSincePreviousContact > FMath::Max(0.02f, WaterContactContinuityGrace))
	{
		AccumulatedWaterSuppression = 0.0f;
	}
	LastMeaningfulWaterContactTime = CurrentTime;

	if (FireState == EVeilstoneFireState::SuppressedByWater)
	{
		ScheduleReignite();
		return;
	}

	const float SafeSuppressionRate = FMath::IsFinite(WaterSuppressionRate)
		? FMath::Max(0.0f, WaterSuppressionRate)
		: 2.0f;
	AccumulatedWaterSuppression = FMath::Max(
		0.0f,
		AccumulatedWaterSuppression + SafeContactStrength * SafeSuppressionRate * ContactDuration);
	const float SafeSuppressionThreshold = FMath::IsFinite(WaterSuppressionThreshold)
		? FMath::Max(KINDA_SMALL_NUMBER, WaterSuppressionThreshold)
		: 1.0f;
	if (AccumulatedWaterSuppression >= SafeSuppressionThreshold)
	{
		EnterWaterSuppressedState(ContactLocation);
	}
}

void AVeilstoneFireVolume::HandleVolumeBeginOverlap(
	UPrimitiveComponent* OverlappedComponent,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComponent,
	int32 OtherBodyIndex,
	bool bFromSweep,
	const FHitResult& SweepResult)
{
	if (!bHasStarted
		|| FireState == EVeilstoneFireState::Stopped
		|| !OtherActor
		|| OtherActor == this)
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
	if (!bHasStarted
		|| FireState == EVeilstoneFireState::Stopped
		|| !OtherActor
		|| OtherActor == this)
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
	if (!bHasStarted || FireState == EVeilstoneFireState::Stopped || !FireVolume)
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
	if (FireState != EVeilstoneFireState::Active || !FireVolume)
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
		&& FireState == EVeilstoneFireState::Active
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

void AVeilstoneFireVolume::StartHeatTimer()
{
	if (FireState == EVeilstoneFireState::Active)
	{
		GetWorldTimerManager().SetTimer(HeatTimerHandle, this,
			&AVeilstoneFireVolume::HeatOverlappingIce, HeatInterval, true);
	}
}

void AVeilstoneFireVolume::HeatOverlappingIce()
{
	if (FireState != EVeilstoneFireState::Active || !FireVolume->IsQueryCollisionEnabled())
	{
		return;
	}

	// BlockAll Ice need not generate overlap events. Query its live collision, including released bodies.
	const FVector Center = FireVolume->GetComponentLocation();
	const FQuat Rotation = FireVolume->GetComponentQuat();
	const FVector Extent = FireVolume->GetScaledBoxExtent();
	const FBox LocalBox(-Extent, Extent);
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
	TArray<FOverlapResult> Hits;
	GetWorld()->OverlapMultiByObjectType(Hits, Center, Rotation, Objects,
		FCollisionShape::MakeBox(Extent), FCollisionQueryParams(SCENE_QUERY_STAT(FireIce), false, this));

	TSet<AVeilstoneIceBlock*> Heated;
	for (const FOverlapResult& Hit : Hits)
	{
		if (!IsValid(this) || FireState != EVeilstoneFireState::Active || Heated.Num() >= 32)
		{
			break;
		}
		AVeilstoneIceBlock* Ice = Cast<AVeilstoneIceBlock>(Hit.GetActor());
		if (!IsValid(Ice) || Hit.GetComponent() != Ice->GetRootComponent() || Heated.Contains(Ice))
		{
			continue;
		}

		// The shape query establishes contact. Project between the two bodies to locate the reaction.
		FVector Contact = Center;
		for (int32 Pass = 0; Pass < 4; ++Pass)
		{
			FVector OnIce;
			if (Hit.GetComponent()->GetClosestPointOnCollision(Contact, OnIce) <= 0.0f)
			{
				break;
			}
			Contact = Center + Rotation.RotateVector(LocalBox.GetClosestPointTo(Rotation.UnrotateVector(OnIce - Center)));
		}
		Heated.Add(Ice);
		Ice->ApplyFireContact(Contact, HeatInterval);
	}
}

void AVeilstoneFireVolume::EnterWaterSuppressedState(const FVector ContactLocation)
{
	if (FireState != EVeilstoneFireState::Active)
	{
		return;
	}

	FireState = EVeilstoneFireState::SuppressedByWater;
	GetWorldTimerManager().ClearTimer(HeatTimerHandle);
	GetWorldTimerManager().ClearTimer(DamageTimerHandle);
	ScheduleReignite();
	OnFireSuppressed(ContactLocation);
}

void AVeilstoneFireVolume::ScheduleReignite()
{
	if (FireState != EVeilstoneFireState::SuppressedByWater)
	{
		return;
	}

	GetWorldTimerManager().ClearTimer(ReigniteTimerHandle);
	GetWorldTimerManager().SetTimer(
		ReigniteTimerHandle,
		this,
		&AVeilstoneFireVolume::HandleReigniteTimer,
		FMath::Max(0.05f, ReigniteDelay),
		false);
}

void AVeilstoneFireVolume::HandleReigniteTimer()
{
	UWorld* World = GetWorld();
	if (!World || FireState != EVeilstoneFireState::SuppressedByWater)
	{
		return;
	}

	const double CurrentTime = World->GetTimeSeconds();
	const float SafeReigniteDelay = FMath::Max(0.05f, ReigniteDelay);
	const double TimeSinceContact = LastMeaningfulWaterContactTime >= 0.0
		? CurrentTime - LastMeaningfulWaterContactTime
		: SafeReigniteDelay;
	if (TimeSinceContact < SafeReigniteDelay - KINDA_SMALL_NUMBER)
	{
		GetWorldTimerManager().SetTimer(
			ReigniteTimerHandle,
			this,
			&AVeilstoneFireVolume::HandleReigniteTimer,
			FMath::Max(0.01f, static_cast<float>(SafeReigniteDelay - TimeSinceContact)),
			false);
		return;
	}

	FireState = EVeilstoneFireState::Active;
	AccumulatedWaterSuppression = 0.0f;
	LastMeaningfulWaterContactTime = -1.0;
	OnFireReignited();
	if (!IsValid(this) || FireState != EVeilstoneFireState::Active)
	{
		return;
	}

	StartHeatTimer();
	RegisterExistingOverlaps();
	UpdateDamageTimerState();
}

void AVeilstoneFireVolume::RegisterActiveInteraction()
{
	if (UWorld* World = GetWorld())
	{
		if (UVeilstoneElementFlowSubsystem* InteractionSubsystem =
			World->GetSubsystem<UVeilstoneElementFlowSubsystem>())
		{
			InteractionSubsystem->RegisterInteractionActor(this);
		}
	}
}

void AVeilstoneFireVolume::UnregisterActiveInteraction()
{
	if (UWorld* World = GetWorld())
	{
		if (UVeilstoneElementFlowSubsystem* InteractionSubsystem =
			World->GetSubsystem<UVeilstoneElementFlowSubsystem>())
		{
			InteractionSubsystem->UnregisterInteractionActor(this);
		}
	}
}
