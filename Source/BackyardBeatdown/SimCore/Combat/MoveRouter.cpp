#include "MoveRouter.h"

#include "../Input/InputBuffer.h"
#include <bit>

namespace
{
    bool MatchesCommand(uint8 Direction, uint8 Buttons, const FBufferedAction& Action)
    {
        return (Direction == 0 || Direction == static_cast<uint8>(Action.Direction)) && (Action.Buttons & Buttons) == Buttons;
    }

    int32 MotionPriority(EMotionType Motion)
    {
        switch (Motion)
        {
        case EMotionType::JustFrame: return 4;
        case EMotionType::CrouchDash: return 3;
        case EMotionType::QCF:
        case EMotionType::QCB: return 2;
        case EMotionType::DoubleTapForward:
        case EMotionType::DoubleTapBack: return 1;
        default: return 0;
        }
    }

    int32 CommandPriority(uint8 Direction, uint8 Buttons)
    {
        const int32 Count = std::popcount(static_cast<uint32>(Buttons));
        return 2 * Count + (Direction != 0 && Direction != 5);
    }
}

FMoveRouteResult FMoveRouter::ResolveMove(const FBakedMoveset& Moveset, const FMoveRouteContext& Ctx, const FInputRingBuffer& Buffer)
{
    const FBufferedAction& Action = Buffer.PendingAction;
    FMoveRouteResult Result;
    int32 Best = -1;
    if (Action.RemainingBufferFrames <= 0)
    {
        return Result;
    }
    if (Ctx.ActiveMoveID >= 0)
    {
        const FBakedMove* Active = Moveset.GetMove(Ctx.ActiveMoveID);
        if (!Active || Action.RemainingBufferFrames != FInputRingBuffer::ActionLifetime)
        {
            return Result;
        }
        for (int32 Index = Active->FirstBranch; Index < Active->FirstBranch + Active->BranchCount; ++Index)
        {
            const FBakedStringBranch& Branch = Moveset.GetBranch(Index);
            if (Ctx.StateFrame < Branch.BufferWindowStartFrame || Ctx.StateFrame > Branch.BufferWindowEndFrame ||
                !MatchesCommand(Branch.RequiredDirection, Branch.RequiredButtonMask, Action))
            {
                continue;
            }
            // String priority groups all multi-button branches above specific directions and single-button fallbacks.
            const int32 Priority = CommandPriority(Branch.RequiredDirection, Branch.RequiredButtonMask);
            if (Priority > Best || (Priority == Best && Branch.TargetMoveID < Result.MoveID))
            {
                Best = Priority;
                Result = {Branch.TargetMoveID, Branch.BranchExecuteFrame};
            }
        }
        return Result;
    }
    for (int32 ID = 0; ID < Moveset.Num(); ++ID)
    {
        const FBakedMove& Move = *Moveset.GetMove(ID);
        if (Move.WakeupOption != EWakeupOption::None || (Move.AllowedEntryContexts & EntryContextBit(Ctx.EntryContext)) == 0 ||
            (Move.RequiredStanceID != 0 && Move.RequiredStanceID != Ctx.ActiveStanceID) ||
            !MatchesCommand(Move.RequiredDirection, Move.RequiredButtonMask, Action) ||
            (Move.RequiredMotion == EMotionType::JustFrame &&
                (Action.JustFrameButtons & Move.RequiredButtonMask) != Move.RequiredButtonMask) ||
            (Move.RequiredMotion != EMotionType::None && (Action.MotionMask & MotionBit(Move.RequiredMotion)) == 0))
        {
            continue;
        }
        const int32 Priority = 16 * MotionPriority(Move.RequiredMotion) + CommandPriority(Move.RequiredDirection, Move.RequiredButtonMask);
        if (Priority > Best)
        {
            Best = Priority;
            Result.MoveID = ID;
        }
    }
    return Result;
}
