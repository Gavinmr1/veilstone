#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "VeilstoneHUD.generated.h"

UCLASS()
class AVeilstoneHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

	UPROPERTY(EditDefaultsOnly, Category="Aim", meta=(ClampMin="4", ClampMax="40"))
	float DiamondSize = 12;

	UPROPERTY(EditDefaultsOnly, Category="Aim", meta=(ClampMin="0", ClampMax="1"))
	float DiamondOpacity = .86f;
};
