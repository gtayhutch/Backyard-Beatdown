#pragma once

#include "../Math/FixedMath.h"

struct FFighterSimState;

struct FComboState
{
    int32 HitCount = 0;
    int32 TotalComboDamage = 0;
    int32 JuggleGravityAccumulator = 0;
    int32 TornadoFrames = 0;
    int32 WallHitCount = 0;
    bool bUsedTornado = false;
    bool bIsWallCombo = false;
    uint8 Reserved[2] = {};
};

struct FComboEngine
{
    static int32 GetScalePercent(int32 HitIndex);
    static int32 GetWallScalePercent(int32 HitIndex);
    static void TickBeforeMovement(FFighterSimState& Fighter);
    static void FinishMovement(FFighterSimState& Fighter, FFixed32 FloorZ);
    static void Refloat(FFighterSimState& Fighter, const FFixedVec2& Direction, bool bTornado);
};
