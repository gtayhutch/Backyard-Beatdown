#include "MoveDataAsset.h"
#include "ThrowDataAsset.h"

#include "../SimCore/Combat/BakedMoveset.h"

DEFINE_LOG_CATEGORY_STATIC(LogMoveData, Log, All);

namespace
{
    bool IsCommandValid(uint8 Direction, uint8 Buttons)
    {
        return Direction <= 9 && Buttons > 0 && Buttons <= 0xF;
    }

    bool IsFrameRangeValid(int32 First, int32 Last, int32 Total)
    {
        return First >= 0 && Last >= First && Last < Total;
    }
}

bool BakeMoveset(const UFighterMovesetDataAsset* Source, FBakedMoveset& OutMoveset)
{
    if (!Source)
    {
        return false;
    }
    const auto Reject = [Source](const TCHAR* Reason, int32 MoveID)
    {
        UE_LOG(LogMoveData, Error, TEXT("Moveset '%s', move %d: %s"), *Source->GetPathName(), MoveID, Reason);
        return false;
    };
    FBakedMoveset Candidate;
    TMap<const UMoveDataAsset*, int32> IDs;
    int32 BranchCount = 0;
    for (int32 ID = 0; ID < Source->Moves.Num(); ++ID)
    {
        const UMoveDataAsset* Asset = Source->Moves[ID];
        if (!Asset || IDs.Contains(Asset))
        {
            return Reject(TEXT("Missing or duplicated move asset."), ID);
        }
        IDs.Add(Asset, ID);
        BranchCount += Asset->StringBranches.Num();
    }
    Candidate.Moves.Reserve(Source->Moves.Num());
    Candidate.Branches.Reserve(BranchCount);
    TArray<int32> Incoming;
    Incoming.Init(0, Source->Moves.Num());
    for (int32 ID = 0; ID < Source->Moves.Num(); ++ID)
    {
        const UMoveDataAsset& Asset = *Source->Moves[ID];
        const int64 Total = int64{Asset.StartupFrames} + Asset.ActiveFrames + Asset.RecoveryFrames;
        if (!IsCommandValid(Asset.RequiredDirection, Asset.RequiredButtonMask) ||
            Asset.RequiredMotion > EMotionType::JustFrame || (Asset.AllowedEntryContexts & ~0x7F) != 0 ||
            Asset.RequiredStanceID < 0 || Asset.ExitToStanceID < 0 ||
            Asset.StartupFrames < 0 || Asset.ActiveFrames < 1 || Asset.RecoveryFrames < 0 || Total > MAX_int32 ||
            Asset.Damage < 0 || Asset.ChipDamage < 0 || Asset.HitstopFrames < 0 ||
            Asset.HitLevel > EHitLevel::Unblockable || Asset.TrackingType > ETrackingType::Homing || Asset.CrushProperty > ECrushProperty::LowCrush ||
            (Asset.CrushProperty != ECrushProperty::None && !IsFrameRangeValid(Asset.CrushStartFrame, Asset.CrushEndFrame, static_cast<int32>(Total))) ||
            (Asset.bIsPowerCrush && !IsFrameRangeValid(Asset.ArmorStartFrame, Asset.ArmorEndFrame, static_cast<int32>(Total))) ||
            Asset.LaunchVelocity.ContainsNaN() || Asset.CHLaunchVelocity.ContainsNaN())
        {
            return Reject(TEXT("Invalid command, frame data or combat flags."), ID);
        }
        FBakedMove& Move = Candidate.Moves.AddDefaulted_GetRef();
        Move.MoveID = ID;
        Move.FirstBranch = Candidate.Branches.Num();
        Move.BranchCount = Asset.StringBranches.Num();
        Move.RequiredDirection = Asset.RequiredDirection;
        Move.RequiredButtonMask = Asset.RequiredButtonMask;
        Move.RequiredMotion = Asset.RequiredMotion;
        Move.AllowedEntryContexts = Asset.AllowedEntryContexts;
        Move.RequiredStanceID = Asset.RequiredStanceID;
        Move.StartupFrames = Asset.StartupFrames;
        Move.ActiveFrames = Asset.ActiveFrames;
        Move.RecoveryFrames = Asset.RecoveryFrames;
        Move.HitAdvantage = Asset.HitAdvantage;
        Move.BlockAdvantage = Asset.BlockAdvantage;
        Move.CounterHitAdvantage = Asset.CounterHitAdvantage;
        Move.HitstopFrames = Asset.HitstopFrames;
        Move.HitLevel = Asset.HitLevel;
        Move.TrackingType = Asset.TrackingType;
        Move.CrushProperty = Asset.CrushProperty;
        Move.CrushStartFrame = Asset.CrushStartFrame;
        Move.CrushEndFrame = Asset.CrushEndFrame;
        Move.Damage = Asset.Damage;
        Move.ChipDamage = Asset.ChipDamage;
        Move.bIsPowerCrush = Asset.bIsPowerCrush;
        Move.bBreaksNeutralGuard = Asset.bBreaksNeutralGuard;
        Move.bBreaksWalls = Asset.bBreaksWalls;
        Move.WakeupOption = Asset.WakeupOption;
        Move.bKnocksDownOnCH = Asset.bKnocksDownOnCH;
        Move.bGroundFlips = Asset.bGroundFlips;
        if (Move.WakeupOption != EWakeupOption::None)
        {
            if (Move.WakeupOption < EWakeupOption::WakeupLowKick || Move.WakeupOption > EWakeupOption::SpringKick ||
                Candidate.GetWakeupMove(Move.WakeupOption))
            {
                return Reject(TEXT("Invalid or duplicate wakeup attack."), ID);
            }
            Candidate.WakeupMoveIndices[static_cast<uint8>(Move.WakeupOption)] = ID + 1;
        }
        Move.ArmorStartFrame = Asset.ArmorStartFrame;
        Move.ArmorEndFrame = Asset.ArmorEndFrame;
        Move.bIsTornado = Asset.bIsTornado;
        Move.bIsWallSplat = Asset.bIsWallSplat;
        Move.bHitsGrounded = Asset.bHitsGrounded;
        Move.bIsHeatEngager = Asset.bIsHeatEngager;
        Move.bLaunchesOnHit = Asset.bLaunchesOnHit;
        Move.bLaunchesOnCH = Asset.bLaunchesOnCH;
        Move.ExitToStanceID = Asset.ExitToStanceID;
        Move.bEndsInFullCrouch = Asset.bEndsInFullCrouch;
        Move.LaunchVelocity = FFixedVec3::FromFVector(Asset.LaunchVelocity);
        Move.CHLaunchVelocity = FFixedVec3::FromFVector(Asset.CHLaunchVelocity);
        Move.BakedRootMotionDeltas.Reserve(FMath::Min(Move.TotalFrames(), Asset.BakedRootMotionDeltas.Num()));
        for (int32 Frame = 0; Frame < Move.TotalFrames() && Asset.BakedRootMotionDeltas.IsValidIndex(Frame); ++Frame)
        {
            const FRootMotionFrameAuthoring& Delta = Asset.BakedRootMotionDeltas[Frame];
            Move.BakedRootMotionDeltas.Add({{FFixed32::FromRaw(Delta.DeltaPositionRaw.X),
                FFixed32::FromRaw(Delta.DeltaPositionRaw.Y), FFixed32::FromRaw(Delta.DeltaPositionRaw.Z)}, FFixed32::FromRaw(Delta.DeltaYawRaw)});
        }
        Move.Hitboxes.Reserve(Asset.Hitboxes.Num());
        for (const FHitboxAuthoring& Hitbox : Asset.Hitboxes)
        {
            if (Hitbox.HitID >= 32 || Hitbox.ActiveStartFrame < Move.StartupFrames ||
                !IsFrameRangeValid(Hitbox.ActiveStartFrame, Hitbox.ActiveEndFrame, Move.StartupFrames + Move.ActiveFrames) ||
                Hitbox.Start.ContainsNaN() || Hitbox.End.ContainsNaN() ||
                !FMath::IsFinite(Hitbox.Radius) || Hitbox.Radius < 0.001f)
            {
                return Reject(TEXT("Invalid hit ID, active frame range, or capsule dimensions."), ID);
            }
            Move.Hitboxes.Add({Hitbox.ActiveStartFrame, Hitbox.ActiveEndFrame, Hitbox.HitID,
                {FFixedVec3::FromFVector(Hitbox.Start), FFixedVec3::FromFVector(Hitbox.End), FFixed32::FromFloat(Hitbox.Radius)}});
        }
        for (const FStringBranchAuthoring& Branch : Asset.StringBranches)
        {
            const int32* Target = IDs.Find(Branch.TargetMove.Get());
            if (!Target || !IsCommandValid(Branch.RequiredDirection, Branch.RequiredButtonMask) ||
                !IsFrameRangeValid(Branch.BufferWindowStartFrame, Branch.BufferWindowEndFrame, Move.TotalFrames()) ||
                Branch.BranchExecuteFrame < 0 || Branch.BranchExecuteFrame >= Move.TotalFrames())
            {
                return Reject(TEXT("Invalid string command, target, or timing."), ID);
            }
            Candidate.Branches.Add({*Target, Branch.BufferWindowStartFrame, Branch.BufferWindowEndFrame,
                Branch.BranchExecuteFrame, Branch.RequiredDirection, Branch.RequiredButtonMask});
            ++Incoming[*Target];
        }
    }
    TArray<int32> Ready;
    for (int32 ID = 0; ID < Incoming.Num(); ++ID)
    {
        if (Incoming[ID] == 0)
        {
            Ready.Add(ID);
        }
    }
    for (int32 Index = 0; Index < Ready.Num(); ++Index)
    {
        const FBakedMove& Move = Candidate.Moves[Ready[Index]];
        for (int32 Branch = Move.FirstBranch; Branch < Move.FirstBranch + Move.BranchCount; ++Branch)
        {
            const int32 Target = Candidate.Branches[Branch].TargetMoveID;
            if (--Incoming[Target] == 0)
            {
                Ready.Add(Target);
            }
        }
    }
    if (Ready.Num() != Candidate.Num())
    {
        return Reject(TEXT("String branches contain a cycle."), -1);
    }
    Candidate.Throws.Reserve(Source->Throws.Num());
    TSet<const UThrowDataAsset*> UniqueThrows;
    for (int32 Index = 0; Index < Source->Throws.Num(); ++Index)
    {
        const UThrowDataAsset* Throw = Source->Throws[Index];
        if (!Throw || UniqueThrows.Contains(Throw))
        {
            return Reject(TEXT("Missing or duplicated throw asset."), Index);
        }
        if (!Throw->Bake(Index, Candidate.Throws.AddDefaulted_GetRef()))
        {
            return false;
        }
        UniqueThrows.Add(Throw);
    }
    OutMoveset = MoveTemp(Candidate);
    return true;
}
