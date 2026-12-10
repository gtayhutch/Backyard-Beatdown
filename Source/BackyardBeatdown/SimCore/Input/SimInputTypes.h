#pragma once

#include "CoreTypes.h"
#include "UObject/ObjectMacros.h"
#include "SimInputTypes.generated.h"

enum class EInputBit : uint16
{
    Up = 1 << 0, Down = 1 << 1, Left = 1 << 2, Right = 1 << 3,
    LP_1 = 1 << 4, RP_2 = 1 << 5, LK_3 = 1 << 6, RK_4 = 1 << 7,
    Macro_12 = 1 << 8, Macro_34 = 1 << 9, Heat = 1 << 10, Rage = 1 << 11
};

enum class ENumpadDir : uint8
{
    DownBack = 1, Down = 2, DownForward = 3, Back = 4, Neutral = 5,
    Forward = 6, UpBack = 7, Up = 8, UpForward = 9
};

UENUM(BlueprintType)
enum class EMotionType : uint8
{
    None, DoubleTapForward, DoubleTapBack, QCF, QCB, CrouchDash, JustFrame
};

enum class ESOCDMode : uint8 { Neutral, UpPriority };

constexpr uint16 InputBit(EInputBit Bit) { return static_cast<uint16>(Bit); }
constexpr uint8 LimbBit(EInputBit Bit) { return static_cast<uint8>((InputBit(Bit) >> 4) & 0xF); }
constexpr uint8 MotionBit(EMotionType Motion) { return static_cast<uint8>(1u << static_cast<uint8>(Motion)); }

struct FSimInputFrame
{
    uint16 RawMask = 0;
    ENumpadDir NumpadDir = ENumpadDir::Neutral;
    uint8 NewlyPressedButtons = 0;
    uint8 ReleasedButtons = 0;
    uint8 HeldButtons = 0;
};

struct FInputCommandQuery
{
    EMotionType Motion = EMotionType::None;
    ENumpadDir Direction = ENumpadDir::Neutral;
    uint8 Buttons = 0;
    int32 WindowFrames = 0;
};

struct FBufferedAction
{
    int32 RemainingBufferFrames = 0;
    ENumpadDir Direction = ENumpadDir::Neutral;
    uint8 Buttons = 0;
    uint8 MotionMask = 0;
    uint8 JustFrameButtons = 0;
};
