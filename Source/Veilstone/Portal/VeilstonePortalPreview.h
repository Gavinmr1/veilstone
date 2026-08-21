// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Portal/VeilstonePortalCasterComponent.h"
#include "TimerManager.h"
#include "VeilstonePortalPreview.generated.h"

class AVeilstoneFireVolume;
class AVeilstoneIceBlock;
class AVeilstoneWindVolume;
class USceneComponent;
class UStaticMeshComponent;

/** Presentation lifecycle of an active portal preview. */
UENUM(BlueprintType)
enum class EVeilstonePortalState : uint8
{
	Opening,
	Active,
	Closing,
	Closed
};

/** Temporary element choice used until crystal selection is available. */
UENUM(BlueprintType)
enum class EVeilstoneDebugElement : uint8
{
	Ice,
	Wind,
	Fire
};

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

	/** Spawns the configured Wind force volume from the stored portal target. */
	UFUNCTION(BlueprintCallable, Category="Elements|Wind")
	AVeilstoneWindVolume* SpawnWindVolume();

	/** Spawns the configured Fire damage volume from the stored portal target. */
	UFUNCTION(BlueprintCallable, Category="Elements|Fire")
	AVeilstoneFireVolume* SpawnFireVolume();

	/** Spawns the temporary debug-selected elemental output. */
	UFUNCTION(BlueprintCallable, Category="Elements")
	void SpawnSelectedElement();

	/** Ends portal support for the current output and destroys the portal. */
	UFUNCTION(BlueprintCallable, Category="Portal|Lifecycle")
	void ClosePortal();

	/** Called once when the portal becomes active. */
	UFUNCTION(BlueprintImplementableEvent, Category="Portal|Lifecycle")
	void OnPortalOpened();

	/** Called once when the portal enters its pre-close warning state. */
	UFUNCTION(BlueprintImplementableEvent, Category="Portal|Lifecycle")
	void OnPortalClosing();

	/** Called once after portal support has ended, immediately before destruction. */
	UFUNCTION(BlueprintImplementableEvent, Category="Portal|Lifecycle")
	void OnPortalClosed();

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

	/** Time before automatic closure when the portal enters its warning state. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Portal|Lifecycle", meta=(ClampMin="0.0", Units="s"))
	float ClosingWarningDuration = 1.5f;

	/** Current presentation lifecycle state. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Portal|Lifecycle")
	EVeilstonePortalState PortalState = EVeilstonePortalState::Opening;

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

	/** Actor class spawned as the Wind elemental output. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Elements|Wind")
	TSubclassOf<AVeilstoneWindVolume> WindVolumeClass;

	/** Actor class spawned as the Fire elemental output. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Elements|Fire")
	TSubclassOf<AVeilstoneFireVolume> FireVolumeClass;

	/** Temporary element selection used until crystal selection is implemented. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Debug")
	EVeilstoneDebugElement DebugElement = EVeilstoneDebugElement::Ice;

private:
	void BeginClosingWarning();

	UPROPERTY()
	FVeilstonePortalTarget StoredPortalTarget;

	UPROPERTY()
	TWeakObjectPtr<AVeilstoneIceBlock> SpawnedIceBlock;

	UPROPERTY()
	TWeakObjectPtr<AVeilstoneWindVolume> SpawnedWindVolume;

	UPROPERTY()
	TWeakObjectPtr<AVeilstoneFireVolume> SpawnedFireVolume;

	FTimerHandle PortalLifetimeTimerHandle;
	FTimerHandle ClosingWarningTimerHandle;
};
