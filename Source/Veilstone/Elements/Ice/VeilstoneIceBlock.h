// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Portal/VeilstonePortalCasterComponent.h"
#include "TimerManager.h"
#include "VeilstoneIceBlock.generated.h"

class UPrimitiveComponent;
class UStaticMeshComponent;
class AVeilstoneWaterFlow;

UENUM(BlueprintType)
enum class EVeilstoneIceMeltState : uint8
{
	Solid,
	Melting,
	Melted
};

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

	/** Same local-X leading face for placement and the final obstacle sweep. */
	static FVector GetSweepExtent(const FVector2D& Aperture, float HalfThickness = 1.0f)
	{
		return FVector(HalfThickness, FMath::Max(0.5, Aperture.X * 0.5), FMath::Max(0.5, Aperture.Y * 0.5));
	}

	/** One full-strength step of confirmed Fire volume overlap. */
	void ApplyFireContact(const FVector& ContactLocation, float Duration);

	UFUNCTION(BlueprintImplementableEvent, Category="Elements|Ice|Presentation")
	void OnIceMeltingStarted(FVector ContactLocation);

	UFUNCTION(BlueprintImplementableEvent, Category="Elements|Ice|Presentation")
	void OnIceMelted(FVector MeltLocation);

	/** Starts the block emerging outward from a valid portal target. */
	UFUNCTION(BlueprintCallable, Category="Elements|Ice")
	void InitializeFromPortalTarget(const FVeilstonePortalTarget& Target);

	/** Sets the gameplay cross-section supplied by the spawning portal. */
	UFUNCTION(BlueprintCallable, Category="Elements|Ice")
	void SetPortalDimensions(float Width, float Height);

	/** Ends magical support and releases the completed Ice structure to physics. */
	UFUNCTION(BlueprintCallable, Category="Elements|Ice|Lifecycle")
	void OnPortalClosed();

	/** Called once when valid portal-driven growth begins. */
	UFUNCTION(BlueprintImplementableEvent, Category="Elements|Ice|Presentation")
	void OnIceGrowthStarted();

	/** Called once when the Ice reaches its resolved extrusion length. */
	UFUNCTION(BlueprintImplementableEvent, Category="Elements|Ice|Presentation")
	void OnIceGrowthCompleted();

	/** Called once when portal support ends and physics takes over. */
	UFUNCTION(BlueprintImplementableEvent, Category="Elements|Ice|Presentation")
	void OnIceReleased();

	/** Called after C++ applies damage for a qualifying Ice impact. */
	UFUNCTION(BlueprintImplementableEvent, Category="Elements|Ice|Presentation")
	void OnIceImpactDamage(AActor* DamagedActor, float BaseDamage, float FinalDamage, bool bCrushBonusApplied);

	/** Called once when post-impact cleanup begins. */
	UFUNCTION(BlueprintImplementableEvent, Category="Elements|Ice|Presentation")
	void OnIceCleanupStarted();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Elements|Ice|Melting")
	EVeilstoneIceMeltState MeltState = EVeilstoneIceMeltState::Solid;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Elements|Ice|Melting")
	float MeltProgress = 0.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Elements|Ice|Melting", meta=(ClampMin="0"))
	float FireMeltRate = 0.75f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Elements|Ice|Melting", meta=(ClampMin="0.01"))
	float MeltThreshold = 1.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Elements|Ice|Melting")
	TSubclassOf<AVeilstoneWaterFlow> MeltWaterClass;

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

	/** Time available for Blueprint cleanup presentation before destruction. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Ice|Lifecycle", meta=(ClampMin="0.0", Units="s"))
	float CleanupDuration = 1.5f;

	/** Allow released Ice to damage supported test targets based on impact speed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Ice|Impact Damage")
	bool bEnableImpactDamage = true;

	/** Minimum Ice speed required to apply impact damage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Ice|Impact Damage", meta=(ClampMin="0.0", Units="cm/s"))
	float MinimumDamageSpeed = 100.0f;

	/** Ice speed that produces maximum impact damage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Ice|Impact Damage", meta=(ClampMin="0.0", Units="cm/s"))
	float MaximumDamageSpeed = 900.0f;

	/** Damage applied at the minimum qualifying speed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Ice|Impact Damage", meta=(ClampMin="0.0"))
	float MinimumImpactDamage = 20.0f;

	/** Damage applied at or above the maximum damage speed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Ice|Impact Damage", meta=(ClampMin="0.0"))
	float MaximumImpactDamage = 100.0f;

	/** Allow sufficiently fast downward impacts to multiply the normal impact damage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Ice|Impact Damage|Crush")
	bool bEnableCrushBonus = true;

	/** Minimum downward world-space speed required for the crush bonus. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Ice|Impact Damage|Crush", meta=(ClampMin="0.0", Units="cm/s"))
	float CrushDownwardSpeedThreshold = 250.0f;

	/** Damage multiplier at the minimum qualifying downward speed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Ice|Impact Damage|Crush", meta=(ClampMin="1.0"))
	float CrushDamageMultiplier = 1.5f;

	/** Maximum multiplier for a fast downward crush impact. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Elements|Ice|Impact Damage|Crush", meta=(ClampMin="1.0"))
	float MaximumCrushDamageMultiplier = 2.0f;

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
	void BeginCleanup();
	void FinishCleanup();
	void CompleteMelt(const FVector& ContactLocation);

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
	float CurrentLength = 0.0f;
	float GrowthElapsedTime = 0.0f;
	bool bIsGrowing = false;
	bool bHasBeenReleased = false;
	bool bCleanupStarted = false;
	bool bGrowthStartedEventFired = false;
	bool bGrowthCompletedEventFired = false;
	TWeakObjectPtr<AActor> OwningCharacter;
	TMap<TWeakObjectPtr<AActor>, float> LastDamageTimeByActor;
	FTimerHandle CleanupTimerHandle;
};
