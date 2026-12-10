#pragma once

#include "CoreTypes.h"
#include "UObject/ObjectMacros.h"
#include "MoveTypes.generated.h"

UENUM(BlueprintType, meta=(Bitflags, UseEnumValuesAsMaskValuesInEditor="true"))
enum class EEntryContext : uint8
{
    None = 0 UMETA(Hidden),
    Standing = 1 << 0, FullCrouch = 1 << 1, WhileStanding = 1 << 2, WhileRunning = 1 << 3,
    Sidestep = 1 << 4, Backturned = 1 << 5, Stance = 1 << 6
};

constexpr uint16 EntryContextBit(EEntryContext Context) { return static_cast<uint16>(Context); }

UENUM(BlueprintType)
enum class EHitLevel : uint8 { High, Mid, Low, SpecialMid, Unblockable };

UENUM(BlueprintType)
enum class ETrackingType : uint8 { Linear, TracksLeft, TracksRight, Homing };

UENUM(BlueprintType)
enum class ECrushProperty : uint8 { None, HighCrush, LowCrush };
