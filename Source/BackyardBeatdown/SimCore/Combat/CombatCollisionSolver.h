#pragma once

#include "../Types/SimCollisionTypes.h"

struct FBakedMoveset;
struct FCombatAxisFrame;
struct FFighterSimState;
struct FMatchStateSnapshot;

struct FCombatCollisionSolver
{
    static FSimCapsule ToWorld(const FSimCapsule& Capsule, const FFighterSimState& Fighter);
    static FHurtboxProfile GetHurtboxes(const FFighterSimState& Fighter);
    static void ApplyAttackTracking(FMatchStateSnapshot& State, const FBakedMoveset (&Movesets)[2],
        const FCombatAxisFrame (&Axes)[2], uint8 FrozenMask = 0);
    static FFrameHits EvaluateCombatHits(FMatchStateSnapshot& State, const FBakedMoveset (&Movesets)[2], uint8 FrozenMask = 0);
};
