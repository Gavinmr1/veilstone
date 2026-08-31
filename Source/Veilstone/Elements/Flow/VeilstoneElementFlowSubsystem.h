// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "VeilstoneElementFlowSubsystem.generated.h"

class AActor;

/** Lightweight per-world discovery registry for independently simulated elemental flow actors. */
UCLASS()
class VEILSTONE_API UVeilstoneElementFlowSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	void RegisterFlowActor(AActor* FlowActor);
	void UnregisterFlowActor(AActor* FlowActor);
	void GetFlowActorsOfClass(TSubclassOf<AActor> FlowActorClass, TArray<AActor*>& OutActors);

protected:
	virtual void Deinitialize() override;

private:
	TSet<TWeakObjectPtr<AActor>> RegisteredFlowActors;
};
