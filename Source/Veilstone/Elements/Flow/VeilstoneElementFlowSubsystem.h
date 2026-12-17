// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "VeilstoneElementFlowSubsystem.generated.h"

class AActor;

/** Lightweight per-world discovery registry for actors participating in elemental interactions. */
UCLASS()
class VEILSTONE_API UVeilstoneElementFlowSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	void RegisterInteractionActor(AActor* InteractionActor);
	void UnregisterInteractionActor(AActor* InteractionActor);
	void GetInteractionActorsOfClass(
		TSubclassOf<AActor> InteractionActorClass,
		TArray<AActor*>& OutActors,
		int32 MaxResults = MAX_int32);

	/** Compatibility API for independently simulated surface-flow actors. */
	void RegisterFlowActor(AActor* FlowActor);
	void UnregisterFlowActor(AActor* FlowActor);
	void GetFlowActorsOfClass(TSubclassOf<AActor> FlowActorClass, TArray<AActor*>& OutActors);

protected:
	virtual void Deinitialize() override;

private:
	TSet<TWeakObjectPtr<AActor>> RegisteredInteractionActors;
};
