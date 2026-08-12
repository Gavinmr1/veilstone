// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Portal/VeilstonePortalCasterComponent.h"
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

protected:
	virtual void BeginPlay() override;

	/** Root scene component for the preview. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<USceneComponent> SceneRoot;

	/** Visible mesh used to represent the portal preview. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UStaticMeshComponent> PortalMesh;

	/** Time before the preview destroys itself. A non-positive value disables automatic destruction. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Portal|Preview", meta=(ClampMin="0.0", Units="s"))
	float PreviewLifetime = 10.0f;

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
};
