// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "VeilstoneDamageableTarget.generated.h"

class UStaticMeshComponent;

/** Simple concrete target for testing Veilstone damage interactions. */
UCLASS()
class VEILSTONE_API AVeilstoneDamageableTarget : public AActor
{
	GENERATED_BODY()

public:
	AVeilstoneDamageableTarget();

	/** Applies explicit Veilstone damage to this target. */
	UFUNCTION(BlueprintCallable, Category="Combat|Damage")
	void ApplyVeilstoneDamage(float DamageAmount, AActor* DamageCauser);

	UFUNCTION(BlueprintPure, Category="Combat|Health")
	float GetCurrentHealth() const { return CurrentHealth; }

	UFUNCTION(BlueprintPure, Category="Combat|Health")
	bool IsDead() const { return CurrentHealth <= 0.0f; }

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UStaticMeshComponent> TargetMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Health", meta=(ClampMin="0.0"))
	float MaxHealth = 100.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Combat|Health")
	bool bDestroyOnDeath = true;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Combat|Health")
	float CurrentHealth = 0.0f;
};
