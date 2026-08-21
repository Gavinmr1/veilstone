// Copyright Epic Games, Inc. All Rights Reserved.

#include "Elements/Wind/VeilstoneWindVolume.h"

#include "Components/BoxComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "DrawDebugHelpers.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TimerManager.h"

AVeilstoneWindVolume::AVeilstoneWindVolume()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(SceneRoot);

	WindVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("WindVolume"));
	WindVolume->SetupAttachment(SceneRoot);
	WindVolume->SetMobility(EComponentMobility::Movable);
	WindVolume->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WindVolume->SetCollisionObjectType(ECC_WorldDynamic);
	WindVolume->SetCollisionResponseToAllChannels(ECR_Ignore);
	WindVolume->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	WindVolume->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Overlap);
	WindVolume->SetGenerateOverlapEvents(true);
	WindVolume->SetSimulatePhysics(false);
	WindVolume->OnComponentBeginOverlap.AddDynamic(this, &AVeilstoneWindVolume::HandleVolumeBeginOverlap);
	WindVolume->OnComponentEndOverlap.AddDynamic(this, &AVeilstoneWindVolume::HandleVolumeEndOverlap);
}

void AVeilstoneWindVolume::InitializeFromPortalTarget(
	const FVeilstonePortalTarget& Target,
	float PortalWidth,
	float PortalHeight)
{
	if (!Target.bIsValid)
	{
		Destroy();
		return;
	}

	WindDirection = Target.SurfaceNormal.GetSafeNormal();
	if (WindDirection.IsNearlyZero())
	{
		Destroy();
		return;
	}

	WindWidth = FMath::Max(0.0f, PortalWidth);
	WindHeight = FMath::Max(0.0f, PortalHeight);
	WindLength = FMath::Max(0.0f, WindLength);

	SetActorLocationAndRotation(Target.Location, Target.Rotation);
	WindVolume->SetBoxExtent(FVector(WindLength * 0.5f, WindWidth * 0.5f, WindHeight * 0.5f));
	WindVolume->SetRelativeLocation(FVector(WindLength * 0.5f, 0.0f, 0.0f));
	bHasStarted = true;
	WindVolume->SetCollisionEnabled(ECollisionEnabled::QueryOnly);

#if ENABLE_DRAW_DEBUG
	if (bDebugDrawWindVolume)
	{
		constexpr float DebugDuration = 10.0f;
		constexpr float ArrowHeadSize = 24.0f;
		const FVector HalfExtents(WindLength * 0.5f, WindWidth * 0.5f, WindHeight * 0.5f);
		DrawDebugBox(
			GetWorld(),
			WindVolume->GetComponentLocation(),
			HalfExtents,
			WindVolume->GetComponentQuat(),
			FColor::Cyan,
			false,
			DebugDuration,
			0,
			2.0f);
		DrawDebugDirectionalArrow(
			GetWorld(),
			Target.Location,
			Target.Location + WindDirection * WindLength,
			ArrowHeadSize,
			FColor::Yellow,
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
	OnWindStarted();
}

void AVeilstoneWindVolume::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ApplyWindForces();
}

void AVeilstoneWindVolume::OnPortalClosed()
{
	if (bHasStopped)
	{
		return;
	}

	bHasStopped = true;
	SetActorTickEnabled(false);
	OverlappingPhysicsComponents.Reset();
	OverlappingCharacters.Reset();
	WindVolume->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	OnWindStopped();
	Destroy();
}

void AVeilstoneWindVolume::HandleVolumeBeginOverlap(
	UPrimitiveComponent* OverlappedComponent,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComponent,
	int32 OtherBodyIndex,
	bool bFromSweep,
	const FHitResult& SweepResult)
{
	if (!bHasStarted || bHasStopped || !OtherActor || OtherActor == this || !OtherComponent)
	{
		return;
	}

	RegisterEligibleOverlap(OtherActor, OtherComponent);
}

void AVeilstoneWindVolume::HandleVolumeEndOverlap(
	UPrimitiveComponent* OverlappedComponent,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComponent,
	int32 OtherBodyIndex)
{
	if (OtherComponent)
	{
		OverlappingPhysicsComponents.Remove(OtherComponent);
	}

	if (ACharacter* Character = Cast<ACharacter>(OtherActor))
	{
		if (!WindVolume->IsOverlappingActor(Character))
		{
			OverlappingCharacters.Remove(Character);
		}
	}

	UpdateTickState();
}

void AVeilstoneWindVolume::RegisterEligibleOverlap(AActor* OtherActor, UPrimitiveComponent* OtherComponent)
{
	if (!bHasStarted || bHasStopped || !OtherActor || OtherActor == this || !OtherComponent)
	{
		return;
	}

	if (bAffectCharacters)
	{
		if (ACharacter* Character = Cast<ACharacter>(OtherActor))
		{
			const bool bWasAlreadyTracked = OverlappingCharacters.Contains(Character);
			OverlappingCharacters.Add(Character);
			UpdateTickState();

			UCharacterMovementComponent* CharacterMovement = Character->GetCharacterMovement();
			if (!bWasAlreadyTracked
				&& CharacterMovement
				&& (CharacterMovement->MovementMode == MOVE_Walking || CharacterMovement->MovementMode == MOVE_NavWalking))
			{
				const FVector HorizontalWind = FVector::VectorPlaneProject(WindDirection, FVector::UpVector);
				if (!HorizontalWind.IsNearlyZero())
				{
					CharacterMovement->AddImpulse(
						HorizontalWind.GetSafeNormal() * FMath::Max(0.0f, GroundedEntryImpulse),
						true);
				}
			}

			return;
		}
	}

	if (bAffectPhysicsObjects && OtherComponent->IsSimulatingPhysics())
	{
		OverlappingPhysicsComponents.Add(OtherComponent);
		UpdateTickState();
	}
}

void AVeilstoneWindVolume::RegisterExistingOverlaps()
{
	if (!bHasStarted || bHasStopped || !WindVolume)
	{
		return;
	}

	WindVolume->UpdateOverlaps();

	TArray<UPrimitiveComponent*> ExistingOverlappingComponents;
	WindVolume->GetOverlappingComponents(ExistingOverlappingComponents);
	for (UPrimitiveComponent* ExistingComponent : ExistingOverlappingComponents)
	{
		if (IsValid(ExistingComponent))
		{
			RegisterEligibleOverlap(ExistingComponent->GetOwner(), ExistingComponent);
		}
	}
}

void AVeilstoneWindVolume::ApplyWindForces()
{
	if (bHasStopped || WindDirection.IsNearlyZero())
	{
		return;
	}

	for (auto ComponentIterator = OverlappingPhysicsComponents.CreateIterator(); ComponentIterator; ++ComponentIterator)
	{
		UPrimitiveComponent* Component = ComponentIterator->Get();
		if (!bAffectPhysicsObjects
			|| !IsValid(Component)
			|| !Component->IsSimulatingPhysics()
			|| !WindVolume->IsOverlappingComponent(Component))
		{
			ComponentIterator.RemoveCurrent();
			continue;
		}

		Component->AddForce(WindDirection * FMath::Max(0.0f, PhysicsForce));
	}

	for (auto CharacterIterator = OverlappingCharacters.CreateIterator(); CharacterIterator; ++CharacterIterator)
	{
		ACharacter* Character = CharacterIterator->Get();
		UCharacterMovementComponent* CharacterMovement = IsValid(Character)
			? Character->GetCharacterMovement()
			: nullptr;
		const bool bStillOverlapping = IsValid(Character) && WindVolume->IsOverlappingActor(Character);
		if (!bAffectCharacters
			|| !CharacterMovement
			|| !bStillOverlapping)
		{
			CharacterIterator.RemoveCurrent();
			continue;
		}

		const float SafeCharacterForce = FMath::Max(0.0f, CharacterForce);
		const FVector HorizontalWind = FVector::VectorPlaneProject(WindDirection, FVector::UpVector);
		const FVector VerticalWind(0.0f, 0.0f, WindDirection.Z);
		const bool bIsGrounded =
			CharacterMovement->MovementMode == MOVE_Walking
			|| CharacterMovement->MovementMode == MOVE_NavWalking;
		const float HorizontalForceScale = bIsGrounded
			? FMath::Max(0.0f, GroundedHorizontalForceScale)
			: 1.0f;
		const FVector CharacterWindForce =
			HorizontalWind * SafeCharacterForce * HorizontalForceScale
			+ VerticalWind * SafeCharacterForce * FMath::Max(0.0f, VerticalForceScale);

		CharacterMovement->AddForce(CharacterWindForce);
	}

	UpdateTickState();
}

void AVeilstoneWindVolume::UpdateTickState()
{
	SetActorTickEnabled(!bHasStopped && HasTrackedOverlaps());
}

bool AVeilstoneWindVolume::HasTrackedOverlaps() const
{
	return !OverlappingPhysicsComponents.IsEmpty() || !OverlappingCharacters.IsEmpty();
}
