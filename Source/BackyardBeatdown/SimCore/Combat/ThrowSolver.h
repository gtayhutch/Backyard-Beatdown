#pragma once

#include "ThrowTypes.h"

struct FMatchStateSnapshot;
struct FBakedMoveset;
struct FBakedStage;
struct FCombatAxisFrame;

struct FThrowSolver
{
    static bool TryStart(FMatchStateSnapshot& State, int32 FighterIndex, const FBakedMoveset& Moveset,
        const FCombatAxisFrame& Axis);
    static void Tick(FMatchStateSnapshot& State, const FBakedMoveset (&Movesets)[2], const FBakedStage& Stage,
        const FCombatAxisFrame (&Axes)[2], FFixed32 PushRadius, bool bFreezeProgress = false);
};
