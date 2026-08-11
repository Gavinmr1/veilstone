// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Portal/VeilstonePortalCasterComponent.h"
#include "VeilstoneIceBlock.generated.h"

class UStaticMeshComponent;

/** Physics-enabled ice block that emerges from a portal target. */
UCLASS()
class VEILSTONE_API AVeilstoneIceBlock : public AActor
{
	GENERATED_BODY()

public:
	AVeilstoneIceBlock();

	/** Starts the block emerging outward from a valid portal target. */
	UFUNCTION(BlueprintCallable, Category="Elements|Ice")
	void InitializeFromPortalTarget(const FVeilstonePortalTarget& Target);

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Root component and physical body used by the ice block. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UStaticMeshComponent> IceMesh;

	/** Scale applied to the ice block when play begins. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Ice")
	FVector IceScale = FVector(1.0f, 1.0f, 1.0f);

	/** Distance the block travels outward from the portal surface. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Ice", meta=(Units="cm"))
	float EmergenceDistance = 150.0f;

	/** Time taken to move from the portal surface to the final position. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Ice", meta=(ClampMin="0.0", Units="s"))
	float EmergenceDuration = 0.5f;

	/** Enable mesh physics after the emergence movement completes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Ice")
	bool bSimulatePhysicsAfterEmergence = true;

private:
	void CompleteEmergence();

	FVector PortalSurfaceNormal = FVector::ZeroVector;
	FVector EmergenceStartLocation = FVector::ZeroVector;
	FVector EmergenceEndLocation = FVector::ZeroVector;
	float EmergenceElapsedTime = 0.0f;
	bool bIsEmerging = false;
};
