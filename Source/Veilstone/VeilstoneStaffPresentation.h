#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Elements/VeilstoneElement.h"
#include "VeilstoneStaffPresentation.generated.h"

class AVeilstoneCharacter;
class USoundBase;

UENUM(BlueprintType)
enum class EStaffCue : uint8 { Cast, Rejected, Switch, Collect };

/** Owner-only cosmetics. Never feeds transforms or timing back into placement. */
UCLASS()
class UVeilstoneStaffPresentation : public UActorComponent
{
	GENERATED_BODY()

public:
	UVeilstoneStaffPresentation();
	void Cue(EStaffCue Event);
	virtual void TickComponent(float Delta, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(EditDefaultsOnly, Category="Staff", meta=(ClampMin="0", ClampMax="2"))
	float MotionScale = 1.f;

	UPROPERTY(EditDefaultsOnly, Category="Staff", meta=(ClampMin="0", ClampMax="2"))
	float CastScale = 1.f;

	UPROPERTY(EditDefaultsOnly, Category="Staff|Point", meta=(ClampMin="0", ClampMax="55", Units="deg"))
	float PointAngle = 39.f;

	UPROPERTY(EditDefaultsOnly, Category="Staff|Point", meta=(ClampMin="0", ClampMax="16", Units="cm"))
	float Extension = 9.f;

	UPROPERTY(EditDefaultsOnly, Category="Staff|Point", meta=(ClampMin=".1", ClampMax=".8", Units="s"))
	float PointDuration = .10f;

	UPROPERTY(EditDefaultsOnly, Category="Staff|Point", meta=(ClampMin="0", ClampMax=".25", Units="s"))
	float HoldDuration = .05f;

	UPROPERTY(EditDefaultsOnly, Category="Staff|Point", meta=(ClampMin=".1", ClampMax="1", Units="s"))
	float RecoveryDuration = .45f;

	UPROPERTY(EditDefaultsOnly, Category="Staff", meta=(ClampMin="0", ClampMax="2"))
	float GlowScale = 1.f;

	UPROPERTY(EditDefaultsOnly, Category="Staff")
	TMap<EStaffCue, TObjectPtr<USoundBase>> Sounds;

private:
	void AnimateMotes(EVeilstoneElement Element, float Energy);
	void ReadCrystal();

	UPROPERTY(Transient)
	TObjectPtr<USceneComponent> Anchor;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Crystal;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Glow;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Motes;

	FTransform Rest;
	FRotator PreviousView = FRotator::ZeroRotator;
	FVector2D Lag = FVector2D::ZeroVector;
	float Time = 0, Step = 0, Walk = 0, Air = 0, Landing = 0;
	float CastAge = 1, SwitchAge = 1, CollectAge = 1;
	float Gesture = 0, StartGesture = 0, Shake = 0, BaseGlow = 3;
	bool bAccepted = false;
	bool bFalling = false;
	bool bStarted = false;
};
