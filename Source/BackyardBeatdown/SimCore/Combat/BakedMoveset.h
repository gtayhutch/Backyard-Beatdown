#pragma once

#include "Containers/Array.h"
#include "MoveTypes.h"
#include "GroundStateTypes.h"
#include "ThrowTypes.h"
#include "../Input/SimInputTypes.h"
#include "../Math/FixedMath.h"
#include "../Types/SimCollisionTypes.h"
#include "../Types/BakedRootMotion.h"

class UFighterMovesetDataAsset;

struct FBakedStringBranch
{
    int32 TargetMoveID = -1;
    int32 BufferWindowStartFrame = 0;
    int32 BufferWindowEndFrame = 0;
    int32 BranchExecuteFrame = 0;
    uint8 RequiredDirection = 0;
    uint8 RequiredButtonMask = 0;
};

struct FBakedMove
{
    int32 MoveID = -1;
    int32 FirstBranch = 0;
    int32 BranchCount = 0;
    TArray<FHitboxDef> Hitboxes;
    TArray<FBakedRootMotionFrame> BakedRootMotionDeltas;
    uint8 RequiredDirection = 0;
    uint8 RequiredButtonMask = 1;
    EMotionType RequiredMotion = EMotionType::None;
    uint16 AllowedEntryContexts = EntryContextBit(EEntryContext::Standing);
    int32 RequiredStanceID = 0;
    int32 StartupFrames = 10;
    int32 ActiveFrames = 2;
    int32 RecoveryFrames = 18;
    int32 HitAdvantage = 0;
    int32 BlockAdvantage = 0;
    int32 CounterHitAdvantage = 0;
    int32 HitstopFrames = 8;
    EHitLevel HitLevel = EHitLevel::High;
    ETrackingType TrackingType = ETrackingType::Linear;
    ECrushProperty CrushProperty = ECrushProperty::None;
    int32 CrushStartFrame = 0;
    int32 CrushEndFrame = 0;
    int32 Damage = 12;
    int32 ChipDamage = 0;
    bool bIsPowerCrush = false;
    bool bBreaksNeutralGuard = false;
    bool bBreaksWalls = false;
    EWakeupOption WakeupOption = EWakeupOption::None;
    bool bKnocksDownOnCH = false;
    bool bGroundFlips = false;
    int32 ArmorStartFrame = 0;
    int32 ArmorEndFrame = 0;
    bool bIsTornado = false;
    bool bIsWallSplat = false;
    bool bHitsGrounded = false;
    bool bIsHeatEngager = false;
    bool bLaunchesOnHit = false;
    bool bLaunchesOnCH = false;
    int32 ExitToStanceID = 0;
    bool bEndsInFullCrouch = false;
    FFixedVec3 LaunchVelocity{};
    FFixedVec3 CHLaunchVelocity{};

    int32 TotalFrames() const { return StartupFrames + ActiveFrames + RecoveryFrames; }
};

struct FBakedMoveset
{
    const FBakedMove* GetMove(int32 MoveID) const;
    const FBakedStringBranch& GetBranch(int32 BranchIndex) const;
    int32 Num() const { return Moves.Num(); }
    int32 NumThrows() const { return Throws.Num(); }
    const FBakedThrow* GetThrow(int32 ThrowID) const { return Throws.IsValidIndex(ThrowID) ? &Throws[ThrowID] : nullptr; }
    const FBakedMove* GetWakeupMove(EWakeupOption Option) const;

private:
    friend bool BakeMoveset(const UFighterMovesetDataAsset* Source, FBakedMoveset& OutMoveset);
    TArray<FBakedMove> Moves;
    TArray<FBakedStringBranch> Branches;
    TArray<FBakedThrow> Throws;
    int32 WakeupMoveIndices[static_cast<uint8>(EWakeupOption::SpringKick) + 1]{};
};

bool BakeMoveset(const UFighterMovesetDataAsset* Source, FBakedMoveset& OutMoveset);
