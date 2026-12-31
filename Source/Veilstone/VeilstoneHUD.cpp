#include "VeilstoneHUD.h"
#include "Engine/Canvas.h"
#include "VeilstoneCharacter.h"

void AVeilstoneHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas || !Cast<AVeilstoneCharacter>(GetOwningPawn()) || DiamondOpacity <= 0)
	{
		return;
	}
	// Draw in the local player's view rect. This marks the optical axis only.
	const float X = Canvas->SizeX * .5f;
	const float Y = Canvas->SizeY * .5f;
	const float Scale = FMath::Max(.8f, Canvas->SizeY / 1080.f);
	const float R = DiamondSize * Scale * .5f;
	auto Diamond = [&](FLinearColor Color, float Width)
	{
		for (int32 Sign : {-1, 1})
		{
			DrawLine(X, Y - R, X + Sign * R, Y, Color, Width * Scale);
			DrawLine(X + Sign * R, Y, X, Y + R, Color, Width * Scale);
		}
	};
	Diamond(FLinearColor(0, 0, 0, .75f * DiamondOpacity), 3.f);
	Diamond(FLinearColor(1, 1, 1, DiamondOpacity), 1.45f);
}
