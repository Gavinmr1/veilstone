// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "VeilstonePortalPreview.generated.h"

class USceneComponent;
class UStaticMeshComponent;
struct FVeilstonePortalTarget;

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
	float PreviewLifetime = 2.0f;

	/** Scale applied to the preview when play begins. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Portal|Preview")
	FVector PreviewScale = FVector(1.0f, 1.0f, 1.0f);
};
