#include "BakedMoveset.h"

const FBakedMove* FBakedMoveset::GetMove(int32 MoveID) const
{
    return Moves.IsValidIndex(MoveID) ? &Moves[MoveID] : nullptr;
}

const FBakedStringBranch& FBakedMoveset::GetBranch(int32 BranchIndex) const
{
    return Branches[BranchIndex];
}

const FBakedMove* FBakedMoveset::GetWakeupMove(EWakeupOption Option) const
{
    return Option >= EWakeupOption::WakeupLowKick && Option <= EWakeupOption::SpringKick ?
        GetMove(WakeupMoveIndices[static_cast<uint8>(Option)] - 1) : nullptr;
}
