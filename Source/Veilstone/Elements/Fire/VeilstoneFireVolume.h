// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Portal/VeilstonePortalCasterComponent.h"
#include "TimerManager.h"
#include "VeilstoneFireVolume.generated.h"

class UBoxComponent;
class UPrimitiveComponent;
class USceneComponent;

/** Continuous directional damage volume owned by a portal. */
UCLASS()
class VEILSTONE_API AVeilstoneFireVolume : public AActor
{
	GENERATED_BODY()

public:
	AVeilstoneFireVolume();

	/** Configures and starts Fire from a valid portal target. */
	UFUNCTION(BlueprintCallable, Category="Elements|Fire")
	void InitializeFromPortalTarget(
		const FVeilstonePortalTarget& Target,
		float PortalWidth,
		float PortalHeight);

	/** Stops Fire when its owning portal closes. */
	UFUNCTION(BlueprintCallable, Category="Elements|Fire|Lifecycle")
	void OnPortalClosed();

	UFUNCTION(BlueprintImplementableEvent, Category="Elements|Fire|Presentation")
	void OnFireStarted();

	UFUNCTION(BlueprintImplementableEvent, Category="Elements|Fire|Presentation")
	void OnFireStopped();

	UFUNCTION(BlueprintImplementableEvent, Category="Elements|Fire|Presentation")
	void OnFireDamageApplied(AActor* DamagedActor, float DamageAmount);

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UBoxComponent> FireVolume;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Fire|Dimensions", meta=(ClampMin="0.0", Units="cm"))
	float FireWidth = 300.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Fire|Dimensions", meta=(ClampMin="0.0", Units="cm"))
	float FireHeight = 300.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Fire|Dimensions", meta=(ClampMin="0.0", Units="cm"))
	float FireLength = 600.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Fire|Damage", meta=(ClampMin="0.0"))
	float DamagePerSecond = 35.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Fire|Damage", meta=(ClampMin="0.01", Units="s"))
	float DamageInterval = 0.20f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Fire|Damage")
	bool bDamageCharacters = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Fire|Debug")
	bool bDebugDrawFireVolume = false;

private:
	UFUNCTION()
	void HandleVolumeBeginOverlap(
		UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComponent,
		int32 OtherBodyIndex,
		bool bFromSweep,
		const FHitResult& SweepResult);

	UFUNCTION()
	void HandleVolumeEndOverlap(
		UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComponent,
		int32 OtherBodyIndex);

	void RegisterEligibleOverlap(AActor* OtherActor);
	void RegisterExistingOverlaps();
	void ApplyFireDamage();
	void UpdateDamageTimerState();

	FVector FireDirection = FVector::ZeroVector;
	TSet<TWeakObjectPtr<AActor>> OverlappingDamageTargets;
	FTimerHandle DamageTimerHandle;
	bool bHasStarted = false;
	bool bHasStopped = false;
};
