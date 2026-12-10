#pragma once

#include "CoreTypes.h"
#include "UObject/ObjectMacros.h"
#include "GroundStateTypes.generated.h"

UENUM(BlueprintType)
enum class EGroundedOrientation : uint8
{
    FaceUpFeetToward, FaceUpFeetAway, FaceDownFeetToward, FaceDownFeetAway
};

UENUM(BlueprintType)
enum class EWakeupOption : uint8
{
    None, TechRollLeft, TechRollRight, QuickStand, BackRoll, SideRollLeft, SideRollRight,
    WakeupLowKick, WakeupMidKick, AnkleKick, SpringKick
};
