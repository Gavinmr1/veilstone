#include "VeilstoneViewMesh.h"
#include "VeilstoneCharacter.h"
#include "Camera/CameraComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
	// Manny's -X axis runs from wrist to knuckles. Seat the shaft diagonally
	// across the palm so pointing does not require bending the wrist back.
	const FQuat PalmAxis = FRotator(0, -6, 0).Quaternion() * FRotator(15, 0, 0).Quaternion();
	const FTransform PalmInGrip(PalmAxis * FRotator(0, 180, 0).Quaternion(),
		PalmAxis.RotateVector(FVector(-7.1, 3.15, 0)));
}

bool UVeilstoneViewMesh::AttachStaff(USceneComponent& Anchor, const FVector& GripLocal, const FVector& Scale)
{
	const FName Bone(TEXT("hand_r"));
	if (GetBoneIndex(Bone) == INDEX_NONE ||
		!Anchor.AttachToComponent(this, FAttachmentTransformRules::KeepRelativeTransform, Bone))
	{
		return false;
	}
	// Constant hand-space socket. Only the evaluated skeleton moves the prop.
	const FTransform ToPalm = PalmInGrip.Inverse();
	Anchor.SetRelativeTransform(FTransform(ToPalm.GetRotation(),
		ToPalm.TransformPosition(-GripLocal * Scale), Scale));

	// M_Mannequin's FirstPersonOutput uses 1 - SphereMask. Its default ~99 cm
	// world-space blend reaches the glove when looking down or in midair.
	// Keep both glove sections in the same projection as the shaft.
	for (int32 Slot = 0; Slot < GetNumMaterials(); ++Slot)
	{
		if (UMaterialInstanceDynamic* Local = CreateDynamicMaterialInstance(Slot))
		{
			Local->SetScalarParameterValue(TEXT("Scale"), 1.f);
			// The stock neck cutout leaves a thin shell across the lens at jump apex.
			Local->SetScalarParameterValue(TEXT("Head Cutout"), 23.f);
		}
	}
	return true;
}

void UVeilstoneViewMesh::SetStaffGrip(const FTransform& CameraSpaceGrip)
{
	Grip = CameraSpaceGrip;
	bHoldingStaff = true;
}

void UVeilstoneViewMesh::FinalizeBoneTransform()
{
	// Modify only the pending visual pose. The copied head, character mesh and
	// gameplay camera remain untouched. No additional evaluation or pose tick.
	if (bHoldingStaff && bNeedToFlipSpaceBaseBuffers && GetSkeletalMeshAsset())
	{
		const auto* Player = CastChecked<AVeilstoneCharacter>(GetOwner());
		const FReferenceSkeleton& Skeleton = GetSkeletalMeshAsset()->GetRefSkeleton();
		const auto& Bind = Skeleton.GetRefBonePose();
		auto& Pose = GetEditableComponentSpaceTransforms();
		const int32 Head = GetBoneIndex(TEXT("head"));
		const int32 Shoulder = GetBoneIndex(TEXT("upperarm_r"));
		const int32 Elbow = GetBoneIndex(TEXT("lowerarm_r"));
		const int32 Wrist = GetBoneIndex(TEXT("hand_r"));
		const int32 Left = GetBoneIndex(TEXT("upperarm_l"));
		if (Player->IsLocallyControlled() && Pose.IsValidIndex(Head) && Pose.IsValidIndex(Shoulder)
			&& Pose.IsValidIndex(Elbow) && Pose.IsValidIndex(Wrist) && Pose.IsValidIndex(Left))
		{
			const FVector Eye = Pose[Head].TransformPosition(Player->GetFirstPersonCameraComponent()->GetRelativeLocation());
			const FTransform View(GetComponentQuat().Inverse() * Player->GetViewRotation().Quaternion(), Eye);

			// With full first-person projection the unarmed jump's knee tuck can
			// cross the glove at steep downward pitch. Lean the copied body away
			// around the upper spine, keeping the head and camera fixed.
			const double Down = FMath::SmoothStep(35., 70., -Player->GetViewRotation().GetNormalized().Pitch);
			const int32 Chest = GetBoneIndex(TEXT("spine_05"));
			const int32 Pelvis = GetBoneIndex(TEXT("pelvis"));
			if (Down > 0 && Pose.IsValidIndex(Chest) && Pose.IsValidIndex(Pelvis))
			{
				const FVector Pivot = Pose[Chest].GetLocation();
				const FQuat Lean(View.GetUnitAxis(EAxis::Y), FMath::DegreesToRadians(26. * Down));
				for (int32 Bone = Pelvis; Bone < Skeleton.GetRawBoneNum(); ++Bone)
				{
					if (Bone != Chest && !Skeleton.BoneIsChildOf(Bone, Chest)
						&& (Bone == Pelvis || Skeleton.BoneIsChildOf(Bone, Pelvis)))
					{
						Pose[Bone].SetLocation(Pivot + Lean.RotateVector(Pose[Bone].GetLocation() - Pivot));
						Pose[Bone].SetRotation(Lean * Pose[Bone].GetRotation());
					}
				}
				// MM_Jump tucks the knee up to the optical axis for a few frames.
				// Limit hip flexion in the view copy, preserving leg lengths.
				auto LimitTuck = [&](FName ThighName, FName CalfName)
				{
					const int32 Thigh = GetBoneIndex(ThighName);
					const int32 Calf = GetBoneIndex(CalfName);
					if (!Pose.IsValidIndex(Thigh) || !Pose.IsValidIndex(Calf))
					{
						return;
					}
					const FVector Hip = Pose[Thigh].GetLocation();
					const FVector Leg = View.InverseTransformVectorNoScale(Pose[Calf].GetLocation() - Hip);
					const double Pitch = FMath::Atan2(Leg.Z, Leg.X);
					const double Limit = FMath::DegreesToRadians(95. - 135. * Down);
					if (Pitch <= Limit || Leg.X <= 0)
					{
						return;
					}
					const FQuat Drop(View.GetUnitAxis(EAxis::Y), Pitch - Limit);
					for (int32 Bone = Thigh; Bone < Skeleton.GetRawBoneNum(); ++Bone)
					{
						if (Bone == Thigh || Skeleton.BoneIsChildOf(Bone, Thigh))
						{
							Pose[Bone].SetLocation(Hip + Drop.RotateVector(Pose[Bone].GetLocation() - Hip));
							Pose[Bone].SetRotation(Drop * Pose[Bone].GetRotation());
						}
					}
				};
				LimitTuck(TEXT("thigh_r"), TEXT("calf_r"));
				LimitTuck(TEXT("thigh_l"), TEXT("calf_l"));
			}

			// The grip origin is the shaft axis at the middle knuckle. Manny's
			// right fingers extend down local -X and curl toward local +Y.
			FTransform Hand = PalmInGrip * Grip;
			const double Upper = Bind[Elbow].GetTranslation().Size();
			const double Lower = Bind[Wrist].GetTranslation().Size();
			const FVector Socket(-1, 19, -16);
			// Solve backwards from the power grip. Keep the elbow slightly out
			// and below the hand axis. Limit shoulder travel, moving the entire
			// forearm and its attached staff together when the goal is too far.
			const FVector Knuckles = Hand.GetRotation().RotateVector(-FVector::ForwardVector);
			const FVector Forearm = (Knuckles + FVector(0, -.09, .17)).GetSafeNormal();
			const FVector Goal = Hand.GetLocation() - Lower * Forearm;
			const FVector UpperAxis = (Goal - Socket).GetSafeNormal();
			const FVector Joint = Socket + UpperAxis * FMath::Clamp((Goal - Socket).Size(), Upper - 5., Upper + 10.);
			const FVector Start = Joint - Upper * UpperAxis;
			Hand.SetLocation(Joint + Lower * Forearm);
			// Preserve the bind-pose roll between lowerarm_r and hand_r.
			const FQuat Neutral = Hand.GetRotation() * Bind[Wrist].GetRotation().Inverse();
			const FQuat ForeRotation = FQuat::FindBetweenNormals(Neutral.RotateVector(-FVector::ForwardVector), Forearm) * Neutral;
			const FQuat UpperRotation = FQuat::FindBetweenNormals(Forearm, UpperAxis) * ForeRotation;
			Pose[Shoulder] = FTransform(UpperRotation, Start) * View;
			Pose[Elbow] = FTransform(ForeRotation, Joint) * View;
			Pose[Wrist] = Hand * View;

			// Rest the free arm down alongside the torso. Rebuild the two small
			// arm subtrees from local bind offsets, including Manny's twist bones.
			Pose[Left] = FTransform(FRotator(-72, -18, 0), FVector(-7, -19, -16)) * View;
			for (int32 Bone = Left + 1; Bone < Skeleton.GetRawBoneNum(); ++Bone)
			{
				if (Bone == Shoulder || Bone == Elbow || Bone == Wrist ||
					(!Skeleton.BoneIsChildOf(Bone, Shoulder) && !Skeleton.BoneIsChildOf(Bone, Left)))
				{
					continue;
				}
				const int32 Parent = Skeleton.GetParentIndex(Bone);
				Pose[Bone] = Bind[Bone] * Pose[Parent];
			}

			// Absolute phalanx angles around a roughly 4 cm cylinder. Preserve
			// knuckle spacing, individual segment lengths and thumb opposition.
			auto Curl = [&](FName Root, FRotator A, FRotator B, FRotator C)
			{
				int32 Bone = GetBoneIndex(Root);
				for (FRotator Rotation : { A, B, C })
				{
					if (!Pose.IsValidIndex(Bone))
					{
						break;
					}
					const int32 Parent = Skeleton.GetParentIndex(Bone);
					Pose[Bone] = Bind[Bone] * Pose[Parent];
					Pose[Bone].SetRotation(Pose[Wrist].GetRotation() * Rotation.Quaternion());
					if (!Pose.IsValidIndex(Bone + 1) || Skeleton.GetParentIndex(Bone + 1) != Bone)
					{
						break;
					}
					++Bone;
				}
			};
			Curl(TEXT("index_01_r"), {-4,-55,4}, {-2,-134,4}, {0,-191,5});
			Curl(TEXT("middle_01_r"), {0,-69,0}, {0,-145,0}, {0,-202,0});
			Curl(TEXT("ring_01_r"), {1,-71,-5}, {1,-145,-5}, {0,-199,-5});
			Curl(TEXT("pinky_01_r"), {3,-66,-9}, {1,-135,-9}, {1,-190,-9});
			Curl(TEXT("thumb_01_r"), {-22,-45,77}, {23,-48,85}, {26,20,92});
		}
	}
	Super::FinalizeBoneTransform();
}
