#pragma once

#include "FighterStateTypes.h"
#include "../Math/FixedMath.h"

struct FFighterSimState;
struct FCombatAxisFrame;
struct FBakedMoveset;
struct FBakedMove;

struct FFighterStateMachine
{
    static uint16 TickFighter(FFighterSimState& Fighter, const FBakedMoveset& Moveset,
        const FCombatAxisFrame& Axis, uint16 MovementInput);
    static void FinishMovement(FFighterSimState& Fighter);
    static void BufferStringFollowup(FFighterSimState& Fighter, const FBakedMoveset& Moveset);
    static void StartBakedMove(FFighterSimState& Fighter, const FBakedMove& Move);
    static void EnterHitstun(FFighterSimState& Fighter, int32 Frames, bool bCounterHit = false);
    static void EnterBlockstun(FFighterSimState& Fighter, int32 Frames, bool bLow);
    static void EnterLaunch(FFighterSimState& Fighter, const FFixedVec3& Velocity);
};
