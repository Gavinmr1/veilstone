// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "VeilstoneElement.generated.h"

/** Element types available to Veilstone gameplay systems. */
UENUM(BlueprintType)
enum class EVeilstoneElement : uint8
{
	Ice,
	Wind,
	Fire,
	Magma,
	Water
};
