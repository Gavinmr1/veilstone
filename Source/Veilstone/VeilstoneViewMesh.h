#pragma once

#include "CoreMinimal.h"
#include "Components/SkeletalMeshComponent.h"
#include "VeilstoneViewMesh.generated.h"

/** Manny first-person arm layer, evaluated after the copy pose and FP warp rig. */
UCLASS()
class UVeilstoneViewMesh : public USkeletalMeshComponent
{
	GENERATED_BODY()

public:
	bool AttachStaff(USceneComponent& Anchor, const FVector& GripLocal, const FVector& Scale);
	void SetStaffGrip(const FTransform& CameraSpaceGrip);
	virtual void FinalizeBoneTransform() override;

private:
	FTransform Grip = FTransform::Identity;
	bool bHoldingStaff = false;
};
