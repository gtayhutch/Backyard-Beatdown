#pragma once

#include "../Input/SimInputTypes.h"
#include "../Math/FixedMath.h"
#include "ThrowTypes.generated.h"

UENUM(BlueprintType)
enum class EThrowCategory : uint8 { Generic, Command, CrouchThrow, SideThrowLeft, SideThrowRight, BackThrow };

UENUM(BlueprintType)
enum class EThrowBreakButton : uint8 { LP_1, RP_2, Both_12, AnyGeneric_1Or2, Unbreakable };

struct FBakedThrow
{
    int32 ThrowID = -1;
    uint8 RequiredDirection = 0;
    uint8 RequiredButtonMask = 5;
    EMotionType RequiredMotion = EMotionType::None;
    EThrowCategory Category = EThrowCategory::Generic;
    EThrowBreakButton BreakButton = EThrowBreakButton::AnyGeneric_1Or2;
    uint8 EndKnockdownOrientation = 0;
    int32 StartupFrames = 12;
    int32 ActiveFrames = 2;
    int32 WhiffRecoveryFrames = 26;
    FFixed32 ThrowRange = FFixed32::FromInt(115);
    FFixed32 MaxAngleToleranceDeg = FFixed32::FromInt(45);
    int32 BreakWindowFrames = 20;
    int32 TotalLockFrames = 65;
    int32 Damage = 35;
    int32 BreakAttackerAdvantage = 0;
    bool bTriggersWallSplat = false;
    bool bSideSwitchOnComplete = false;
};

struct FThrowLockState
{
    int32 AttackerIndex = -1;
    int32 ThrowID = -1;
    int32 LockFrame = 0;
    int32 EffectiveBreakWindow = 0;
    int32 FirstAttemptFrame = 0;
    EThrowBreakButton EffectiveBreak = EThrowBreakButton::Unbreakable;
    uint8 AttemptButtons = 0;
    bool bActive = false;
    bool bBreakAttempted = false;
    bool bBreakFailed = false;
    uint8 Reserved[3] = {};
};
