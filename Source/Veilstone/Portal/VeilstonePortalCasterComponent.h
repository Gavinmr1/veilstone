// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "VeilstonePortalCasterComponent.generated.h"

class AActor;
class AVeilstonePortalPreview;

USTRUCT(BlueprintType)
struct FVeilstonePortalTarget
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category="Portal Target")
	bool bIsValid = false;

	UPROPERTY(BlueprintReadOnly, Category="Portal Target")
	FVector Location = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Portal Target")
	FVector SurfaceNormal = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category="Portal Target")
	FRotator Rotation = FRotator::ZeroRotator;

	UPROPERTY(BlueprintReadOnly, Category="Portal Target")
	TObjectPtr<AActor> HitActor = nullptr;

	UPROPERTY(BlueprintReadOnly, Category="Portal Target")
	FName HitComponentName = NAME_None;
};

/** Finds a portal placement target on the surface viewed by the owning pawn. */
UCLASS(ClassGroup=(Veilstone), meta=(BlueprintSpawnableComponent))
class VEILSTONE_API UVeilstonePortalCasterComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UVeilstonePortalCasterComponent();

	/** Finds a valid blocking surface in the owning pawn's view. */
	UFUNCTION(BlueprintCallable, Category="Portal|Targeting")
	bool FindPortalTarget(FVeilstonePortalTarget& OutTarget) const;

	/** Spawns the configured visual preview for a valid portal target. */
	UFUNCTION(BlueprintCallable, Category="Portal|Preview")
	AVeilstonePortalPreview* SpawnPortalPreview(const FVeilstonePortalTarget& Target);

private:
	/** Maximum distance to search for a portal surface. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Portal|Targeting", meta=(AllowPrivateAccess="true", ClampMin="0.0", Units="cm"))
	float CastDistance = 3000.0f;

	/** Distance to move the target away from the hit surface. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Portal|Targeting", meta=(AllowPrivateAccess="true", Units="cm"))
	float SurfaceOffset = 2.0f;

	/** Actor class used to visualize a valid portal placement target. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Portal|Preview", meta=(AllowPrivateAccess="true"))
	TSubclassOf<AVeilstonePortalPreview> PortalPreviewClass;

	/** Draw the resolved portal target in the world. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Portal|Debug", meta=(AllowPrivateAccess="true"))
	bool bDrawDebugTarget = true;

	/** Time that portal target debug shapes remain visible. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Portal|Debug", meta=(AllowPrivateAccess="true", ClampMin="0.0", Units="s"))
	float DebugDisplayDuration = 2.0f;
};
