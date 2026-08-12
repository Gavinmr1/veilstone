// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Portal/VeilstonePortalCasterComponent.h"
#include "TimerManager.h"
#include "VeilstoneIceBlock.generated.h"

class UPrimitiveComponent;
class UStaticMeshComponent;

/** Orientation of the portal surface that produced an elemental output. */
UENUM(BlueprintType)
enum class EVeilstonePortalSurfaceType : uint8
{
	Floor,
	Wall,
	Ceiling,
	Sloped
};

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

	/** Sets the gameplay cross-section supplied by the spawning portal. */
	UFUNCTION(BlueprintCallable, Category="Elements|Ice")
	void SetPortalDimensions(float Width, float Height);

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Root component and physical body used by the ice block. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components")
	TObjectPtr<UStaticMeshComponent> IceMesh;

	/** Width of the extruded ice along its local Y axis. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Ice|Dimensions", meta=(ClampMin="0.0", Units="cm"))
	float IceWidth = 300.0f;

	/** Height of the extruded ice along its local Z axis. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Ice|Dimensions", meta=(ClampMin="0.0", Units="cm"))
	float IceHeight = 300.0f;

	/** Maximum length the ice may extrude along its local X axis. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Ice|Dimensions", meta=(ClampMin="0.0", Units="cm"))
	float MaxLength = 600.0f;

	/** Time taken to grow from zero to the resolved extrusion length. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Ice|Growth", meta=(ClampMin="0.0", Units="s"))
	float GrowthDuration = 0.75f;

	/** Gap left between the ice front and blocking world geometry. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Ice|Growth", meta=(ClampMin="0.0", Units="cm"))
	float ObstacleClearance = 2.0f;

	/** Time the completed ice remains stable before physics is released. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Ice|Lifecycle", meta=(ClampMin="0.0", Units="s"))
	float SupportedLifetime = 10.0f;

	/** Time between the first released impact and destruction. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Ice|Lifecycle", meta=(ClampMin="0.0", Units="s"))
	float PostImpactLifetime = 1.5f;

	/** Minimum upward-facing normal Z value classified as a floor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Ice|Platform", meta=(ClampMin="-1.0", ClampMax="1.0"))
	float FloorNormalThreshold = 0.75f;

	/** Maximum downward-facing normal Z value classified as a ceiling. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Ice|Platform", meta=(ClampMin="-1.0", ClampMax="1.0"))
	float CeilingNormalThreshold = -0.75f;

	/** Allow floor-cast ice to carry players as a moving platform during emergence. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Ice|Platform")
	bool bEnableFloorPlatformDuringEmergence = true;

	/** Resolved orientation of the portal surface used to initialize this block. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Elements|Ice|Platform")
	EVeilstonePortalSurfaceType SurfaceType = EVeilstonePortalSurfaceType::Sloped;

private:
	EVeilstonePortalSurfaceType ClassifySurface(const FVector& SurfaceNormal) const;
	float ResolveMaximumLength(const FVeilstonePortalTarget& Target) const;
	void UpdateGrowthGeometry(float Length);
	void CompleteGrowth();
	void ReleaseSupport();

	UFUNCTION()
	void HandleIceMeshHit(
		UPrimitiveComponent* HitComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComponent,
		FVector NormalImpulse,
		const FHitResult& Hit);

	FVector PortalSurfaceNormal = FVector::ZeroVector;
	FVector PortalLocation = FVector::ZeroVector;
	float ResolvedFinalLength = 0.0f;
	float GrowthElapsedTime = 0.0f;
	bool bIsGrowing = false;
	bool bHasBeenReleased = false;
	bool bCleanupStarted = false;
	FTimerHandle SupportTimerHandle;
};
