// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Portal/VeilstonePortalCasterComponent.h"
#include "TimerManager.h"
#include "VeilstonePortalPreview.generated.h"

class AVeilstoneIceBlock;
class USceneComponent;
class UStaticMeshComponent;

/** Transient visual preview for a valid portal placement target. */
UCLASS()
class VEILSTONE_API AVeilstonePortalPreview : public AActor
{
	GENERATED_BODY()

public:
	AVeilstonePortalPreview();

	/** Positions the preview using a valid portal target. */
	UFUNCTION(BlueprintCallable, Category="Portal|Preview")
	void InitializeFromTarget(const FVeilstonePortalTarget& Target);

	/** Spawns the configured ice block from the stored portal target. */
	UFUNCTION(BlueprintCallable, Category="Elements|Ice")
	AVeilstoneIceBlock* SpawnIceBlock();

	/** Ends portal support for the current output and destroys the portal. */
	UFUNCTION(BlueprintCallable, Category="Portal|Lifecycle")
	void ClosePortal();

protected:
	virtual void BeginPlay() override;

	/** Root scene component for the preview. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<USceneComponent> SceneRoot;

	/** Visible mesh used to represent the portal preview. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UStaticMeshComponent> PortalMesh;

	/** Time before the portal closes. A non-positive value disables automatic closing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Portal|Lifecycle", meta=(ClampMin="0.0", Units="s"))
	float PortalLifetime = 10.0f;

	/** True after portal close handling has run. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Portal|Lifecycle")
	bool bHasClosed = false;

	/** Scale applied to the preview when play begins. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Portal|Preview")
	FVector PreviewScale = FVector(1.0f, 1.0f, 1.0f);

	/** Gameplay width available through the portal opening. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Portal|Dimensions", meta=(ClampMin="0.0", Units="cm"))
	float PortalWidth = 300.0f;

	/** Gameplay height available through the portal opening. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Portal|Dimensions", meta=(ClampMin="0.0", Units="cm"))
	float PortalHeight = 300.0f;

	/** Actor class spawned as the Ice elemental output. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Elements|Ice")
	TSubclassOf<AVeilstoneIceBlock> IceBlockClass;

private:
	UPROPERTY()
	FVeilstonePortalTarget StoredPortalTarget;

	UPROPERTY()
	TWeakObjectPtr<AVeilstoneIceBlock> SpawnedIceBlock;

	FTimerHandle PortalLifetimeTimerHandle;
};
