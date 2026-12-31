#include "VeilstoneStaffPresentation.h"
#include "VeilstoneCharacter.h"
#include "VeilstoneViewMesh.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sound/SoundBase.h"

namespace
{
	const FName Strength(TEXT("EmissiveStrength"));
	const FVector GripLocal(0, 0, -10.5);

	float Pulse(float Age, float Duration)
	{
		return Age >= Duration ? 0.f : FMath::Square(FMath::Sin(PI * Age / Duration));
	}
}

UVeilstoneStaffPresentation::UVeilstoneStaffPresentation()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

void UVeilstoneStaffPresentation::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	TInlineComponentArray<USceneComponent*> Parts(GetOwner());
	for (USceneComponent* Part : Parts)
	{
		if (Part->GetFName() == TEXT("StaffAnchor"))
		{
			Anchor = Part;
		}
		if (Part->GetFName() == TEXT("CrystalMesh"))
		{
			Crystal = Cast<UStaticMeshComponent>(Part);
		}
	}
	if (Anchor && Crystal && Crystal->GetAttachParent() == Anchor)
	{
		Rest = Anchor->GetRelativeTransform();
		// Bring the prop within arm's reach, retaining its projected size.
		Rest.SetLocation(Rest.GetLocation() * .8 + FVector(0, -2, 5));
		Rest.SetScale3D(Rest.GetScale3D() * .8);
		auto* Player = CastChecked<AVeilstoneCharacter>(GetOwner());
		AddTickPrerequisiteComponent(Player->GetCharacterMovement());
		Player->GetFirstPersonMesh()->AddTickPrerequisiteComponent(this);
		SetComponentTickEnabled(true);
	}
}

void UVeilstoneStaffPresentation::ReadCrystal()
{
	// Blueprint applies the selected color and intensity synchronously.
	Glow = Cast<UMaterialInstanceDynamic>(Crystal->GetMaterial(0));
	if (Glow)
	{
		BaseGlow = Glow->K2_GetScalarParameterValue(Strength);
		for (UStaticMeshComponent* Mote : Motes)
		{
			Mote->SetMaterial(0, Glow);
		}
	}
}

void UVeilstoneStaffPresentation::Cue(EStaffCue Event)
{
	if (!CastChecked<AVeilstoneCharacter>(GetOwner())->IsLocallyControlled())
	{
		return;
	}
	if (const auto* Sound = Sounds.Find(Event))
	{
		UGameplayStatics::PlaySound2D(this, Sound->Get(), .35f);
	}
	switch (Event)
	{
	case EStaffCue::Cast:
	case EStaffCue::Rejected:
		bAccepted = Event == EStaffCue::Cast;
		StartGesture = Gesture;
		CastAge = 0;
		break;
	case EStaffCue::Switch:
		SwitchAge = 0;
		if (Crystal)
		{
			ReadCrystal();
		}
		break;
	case EStaffCue::Collect:
		CollectAge = 0;
		break;
	}
}

void UVeilstoneStaffPresentation::TickComponent(float Delta, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(Delta, TickType, TickFunction);
	const auto* Player = CastChecked<AVeilstoneCharacter>(GetOwner());
	if (!Player->IsLocallyControlled() || Delta <= 0)
	{
		return;
	}
	const FRotator View = Player->GetControlRotation();
	if (!bStarted)
	{
		auto* Mesh = Cast<UVeilstoneViewMesh>(Player->GetFirstPersonMesh());
		if (!Mesh || !Mesh->AttachStaff(*Anchor, GripLocal, Rest.GetScale3D()))
		{
			SetComponentTickEnabled(false);
			return;
		}
		bStarted = true;
		PreviousView = View;
		ReadCrystal();
		// Reuse the approved opaque crystal and its MID. No emitters or lights.
		for (int32 Index = 0; Index < 5; ++Index)
		{
			auto* Mote = NewObject<UStaticMeshComponent>(GetOwner(), NAME_None, RF_Transient);
			Mote->SetupAttachment(Anchor);
			Mote->SetStaticMesh(Crystal->GetStaticMesh());
			Mote->SetMaterial(0, Crystal->GetMaterial(0));
			Mote->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Mote->SetGenerateOverlapEvents(false);
			Mote->SetCanEverAffectNavigation(false);
			Mote->SetCastShadow(false);
			Mote->SetOnlyOwnerSee(true);
			Mote->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
			Mote->RegisterComponent();
			Motes.Add(Mote);
		}
	}

	Time += Delta;
	CastAge += Delta;
	SwitchAge += Delta;
	CollectAge += Delta;
	const auto Blend = [Delta](float Rate) { return 1.f - FMath::Exp(-Rate * Delta); };
	const FRotator Turn = (View - PreviousView).GetNormalized();
	PreviousView = View;
	const FVector2D Rate = FVector2D(Turn.Yaw, Turn.Pitch) / (Delta * 220.f);
	Lag += (Rate.GetSafeNormal() * FMath::Min(1., Rate.Size()) - Lag) * Blend(11);

	const FVector Velocity = Player->GetVelocity();
	const bool Falling = Player->GetCharacterMovement()->IsFalling();
	if (!Falling && bFalling)
	{
		Landing = FMath::Clamp(-Air, .25f, 1.f);
	}
	bFalling = Falling;
	Air += ((Falling ? FMath::Clamp(float(Velocity.Z / 440.), -1.f, 1.f) : 0.f) - Air) * Blend(12);
	Landing *= FMath::Exp(-10.f * Delta);
	const float Speed = FMath::Min(1.f, float(Velocity.Size2D() / 500.));
	Walk += ((Falling ? 0.f : Speed) - Walk) * Blend(9);
	Step += Delta * (4.f + 5.f * Speed);
	const float Sway = Walk * FMath::Sin(Step);
	const float Lift = .26f * FMath::Sin(Time * 1.8f) - .43f * Walk * FMath::Cos(2 * Step)
		- Air * .8f - Landing * 1.65f - Lag.Y;

	// Restart from the current pose, even on a rejection during extension.
	const float Reach = FMath::InterpEaseOut(0.f, 1.f, FMath::Min(1.f, CastAge / PointDuration), 2.4f);
	const float HoldEnd = PointDuration + HoldDuration;
	const float Return = FMath::SmoothStep(HoldEnd, HoldEnd + RecoveryDuration, CastAge);
	Gesture = bAccepted ? FMath::Lerp(StartGesture, 1.f, Reach) * (1 - Return)
		: StartGesture * (1 - FMath::SmoothStep(0.f, .16f, CastAge));
	const float Refusal = bAccepted ? 0 : Pulse(CastAge, .20f);
	Shake += (Refusal - Shake) * Blend(34);
	const float Switch = Pulse(SwitchAge, .32f);
	const float Surge = Pulse(CollectAge, .55f);
	const float CastPulse = bAccepted ? Pulse(CastAge, 2 * PointDuration) : 0;
	const float Weight = FMath::Min(1.05f, Gesture * CastScale);
	const float Motion = MotionScale * (1 - .6f * Gesture);
	const FVector Offset = Motion * FVector(.18f * Sway, .64f * Sway - Lag.X, Lift)
		+ Weight * FVector(Extension, -6, 3.5) + CastScale * FVector(-.9 * Shake, .45 * Shake, -.65 * Switch + Shake);
	const FRotator Tilt(-PointAngle * Weight + .42f * Lift * Motion - 5 * Shake,
		-Lag.X * Motion, Motion * Sway - 7 * Weight + CastScale * (2 * Shake + 1.5f * Switch));
	// This is a goal only. The evaluated hand owns the visible anchor.
	const FVector Pivot = Rest.TransformPosition(GripLocal) + Offset;
	const FQuat Rotation = Tilt.Quaternion() * Rest.GetRotation();
	if (auto* Mesh = Cast<UVeilstoneViewMesh>(Player->GetFirstPersonMesh()))
	{
		Mesh->SetStaffGrip(FTransform(Rotation, Pivot));
	}

	const float Flicker = bAccepted ? 0 : Pulse(CastAge, .22f) * (.55f + .4f * FMath::Cos(66 * CastAge));
	const float Energy = FMath::Max3(CastPulse, Surge, Switch);
	if (Glow)
	{
		const float Gain = 1.65f * CastPulse + .85f * Switch + 1.2f * Surge
			- .78f * Pulse(SwitchAge, .105f) - Flicker + .055f * FMath::Sin(Time * 2.6f);
		Glow->SetScalarParameterValue(Strength, BaseGlow * FMath::Max(.04f, 1 + GlowScale * Gain));
	}
	AnimateMotes(Player->GetSelectedElement(), Energy);
}

void UVeilstoneStaffPresentation::AnimateMotes(EVeilstoneElement Element, float Energy)
{
	for (int32 I = 0; I < Motes.Num(); ++I)
	{
		const float Seed = I * 2.4f;
		float Angle = Seed;
		float Height = 0;
		float Stretch = 1;
		float Phase = FMath::Frac(Time * .64f + I * .2f);
		float Radius = 4.6f + Energy * 2.f;
		switch (Element)
		{
		case EVeilstoneElement::Ice:
			Angle += Time * .46f;
			Height = 5 - 10 * Phase;
			break;
		case EVeilstoneElement::Wind:
			Angle += Time * 2.7f;
			Height = 3 * FMath::Sin(Angle * 2);
			Stretch = 3;
			break;
		case EVeilstoneElement::Water:
			Angle -= Time * 1.55f;
			Height = 5 * FMath::Sin(Angle + Seed);
			Stretch = 1.9f;
			break;
		case EVeilstoneElement::Fire:
			Height = 14 * Phase - 3;
			Angle += .4f * FMath::Sin(Phase * 8);
			Stretch = 1.45f;
			break;
		case EVeilstoneElement::Magma:
			Phase = FMath::Min(1.f, Phase * 3.f);
			Height = 10 * Phase;
			Radius += 3 * Phase;
			break;
		}
		// Collection converges on the staff and survives immediate pickup destruction.
		const float Gather = Pulse(CollectAge, .44f);
		Radius += Gather * 6;
		Height -= Gather * 4;
		const float Size = (.034f + .033f * Energy) * FMath::Sin(PI * Phase) * GlowScale;
		UStaticMeshComponent* Mote = Motes[I];
		Mote->SetVisibility(Size > .008f);
		if (Size > .008f)
		{
			const FVector Orbit(Radius * FMath::Cos(Angle), Radius * FMath::Sin(Angle), Height);
			const FRotator Spin(Element == EVeilstoneElement::Wind ? 85 : 16, FMath::RadiansToDegrees(Angle) + 90, 0);
			Mote->SetRelativeTransform(FTransform(Spin, Crystal->GetRelativeLocation() + Orbit, FVector(Size, Size, Size * Stretch)));
		}
	}
}
