#pragma once

#include "CoreTypes.h"
#include "UObject/ObjectMacros.h"
#include "StageWallTypes.generated.h"

UENUM(BlueprintType)
enum class EWallProperty : uint8
{
    Standard, HardWall, BreakableWall, BalconyBreak
};
