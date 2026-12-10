#pragma once

#include "GroundStateTypes.h"
#include "../Math/FixedMath.h"

struct FFighterSimState;
struct FCombatAxisFrame;
struct FBakedMove;
struct FBakedMoveset;

struct FGroundStateSolver
{
    static void EnterGrounded(FFighterSimState& Fighter, EGroundedOrientation Orientation, FFixed32 FloorZ, bool bTechWindow);
    static bool TickFighter(FFighterSimState& Fighter, const FBakedMoveset& Moveset, const FCombatAxisFrame& Axis,
        bool bActOnWakeupExit = false);
    static int32 GetWakeupDuration(EWakeupOption Option);
    static void OnLanded(FFighterSimState& Fighter, const FCombatAxisFrame& Axis, FFixed32 FloorZ);
    static void ResolveOTGHit(FFighterSimState& Fighter, const FBakedMove& Move, const FFixedVec2& Direction);
    static bool CanGuardDuringWakeup(const FFighterSimState& Fighter);
    static bool UsesLyingHurtbox(const FFighterSimState& Fighter);
};
