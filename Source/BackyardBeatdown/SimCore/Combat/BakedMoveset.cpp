#include "BakedMoveset.h"

const FBakedMove* FBakedMoveset::GetMove(int32 MoveID) const
{
    return Moves.IsValidIndex(MoveID) ? &Moves[MoveID] : nullptr;
}

const FBakedStringBranch& FBakedMoveset::GetBranch(int32 BranchIndex) const
{
    return Branches[BranchIndex];
}
