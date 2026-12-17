// Copyright Epic Games, Inc. All Rights Reserved.

#include "Elements/Flow/VeilstoneElementFlowSubsystem.h"

#include "GameFramework/Actor.h"

void UVeilstoneElementFlowSubsystem::RegisterInteractionActor(AActor* InteractionActor)
{
	if (IsValid(InteractionActor) && InteractionActor->GetWorld() == GetWorld())
	{
		RegisteredInteractionActors.Add(InteractionActor);
	}
}

void UVeilstoneElementFlowSubsystem::UnregisterInteractionActor(AActor* InteractionActor)
{
	if (InteractionActor)
	{
		RegisteredInteractionActors.Remove(TWeakObjectPtr<AActor>(InteractionActor));
	}
}

void UVeilstoneElementFlowSubsystem::GetInteractionActorsOfClass(
	const TSubclassOf<AActor> InteractionActorClass,
	TArray<AActor*>& OutActors,
	const int32 MaxResults)
{
	OutActors.Reset();
	if (MaxResults <= 0)
	{
		return;
	}

	for (auto ActorIterator = RegisteredInteractionActors.CreateIterator(); ActorIterator; ++ActorIterator)
	{
		AActor* InteractionActor = ActorIterator->Get();
		if (!IsValid(InteractionActor) || InteractionActor->GetWorld() != GetWorld())
		{
			ActorIterator.RemoveCurrent();
			continue;
		}

		if (!InteractionActorClass || InteractionActor->IsA(InteractionActorClass))
		{
			OutActors.Add(InteractionActor);
			if (OutActors.Num() >= MaxResults)
			{
				return;
			}
		}
	}
}

void UVeilstoneElementFlowSubsystem::RegisterFlowActor(AActor* FlowActor)
{
	RegisterInteractionActor(FlowActor);
}

void UVeilstoneElementFlowSubsystem::UnregisterFlowActor(AActor* FlowActor)
{
	UnregisterInteractionActor(FlowActor);
}

void UVeilstoneElementFlowSubsystem::GetFlowActorsOfClass(
	const TSubclassOf<AActor> FlowActorClass,
	TArray<AActor*>& OutActors)
{
	GetInteractionActorsOfClass(FlowActorClass, OutActors);
}

void UVeilstoneElementFlowSubsystem::Deinitialize()
{
	RegisteredInteractionActors.Reset();
	Super::Deinitialize();
}
