#pragma once

#include "BakedMoveset.h"

struct FInputRingBuffer;

struct FMoveRouteContext
{
    EEntryContext EntryContext = EEntryContext::Standing;
    int32 ActiveStanceID = 0;
    int32 ActiveMoveID = -1;
    int32 StateFrame = 0;
};

struct FMoveRouteResult
{
    int32 MoveID = -1;
    int32 BranchExecuteFrame = -1;
};

struct FMoveRouter
{
    static FMoveRouteResult ResolveMove(const FBakedMoveset& Moveset, const FMoveRouteContext& Ctx, const FInputRingBuffer& Buffer);
};
