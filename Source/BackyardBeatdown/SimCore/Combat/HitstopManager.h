#pragma once

#include "CoreTypes.h"

struct FMatchStateSnapshot;
struct FResolvedFrameHits;
struct FBakedMoveset;

struct FHitstopManager
{
    static uint8 Advance(FMatchStateSnapshot& State);
    static void Apply(FMatchStateSnapshot& State, const FResolvedFrameHits& Hits, const FBakedMoveset (&Movesets)[2]);
};
