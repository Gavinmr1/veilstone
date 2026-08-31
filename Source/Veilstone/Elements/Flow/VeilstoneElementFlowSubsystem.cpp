// Copyright Epic Games, Inc. All Rights Reserved.

#include "Elements/Flow/VeilstoneElementFlowSubsystem.h"

#include "GameFramework/Actor.h"

void UVeilstoneElementFlowSubsystem::RegisterFlowActor(AActor* FlowActor)
{
	if (IsValid(FlowActor) && FlowActor->GetWorld() == GetWorld())
	{
		RegisteredFlowActors.Add(FlowActor);
	}
}

void UVeilstoneElementFlowSubsystem::UnregisterFlowActor(AActor* FlowActor)
{
	if (FlowActor)
	{
		RegisteredFlowActors.Remove(TWeakObjectPtr<AActor>(FlowActor));
	}
}

void UVeilstoneElementFlowSubsystem::GetFlowActorsOfClass(
	const TSubclassOf<AActor> FlowActorClass,
	TArray<AActor*>& OutActors)
{
	OutActors.Reset();
	for (auto ActorIterator = RegisteredFlowActors.CreateIterator(); ActorIterator; ++ActorIterator)
	{
		AActor* FlowActor = ActorIterator->Get();
		if (!IsValid(FlowActor) || FlowActor->GetWorld() != GetWorld())
		{
			ActorIterator.RemoveCurrent();
			continue;
		}

		if (!FlowActorClass || FlowActor->IsA(FlowActorClass))
		{
			OutActors.Add(FlowActor);
		}
	}
}

void UVeilstoneElementFlowSubsystem::Deinitialize()
{
	RegisteredFlowActors.Reset();
	Super::Deinitialize();
}
