#pragma once

#include "../Math/FixedMath.h"

struct FMatchStateSnapshot;

struct FCombatAxisFrame
{
    FFixedVec2 ForwardAxis{};
    FFixedVec2 RightAxis{};
    FFixed32 HorizontalDistance{};
    FFixed32 AngleToOpponentDeg{};
};

struct FCombatAxisSolver
{
    static FCombatAxisFrame BuildAxis(const FFixedVec2& Position, const FFixedVec2& OpponentPosition,
        const FFixedVec2& SavedForwardAxis);
    static void UpdateAxes(FMatchStateSnapshot& State, FCombatAxisFrame (&OutAxes)[2], uint8 FrozenMask = 0);
    static void UpdateCameraReference(FMatchStateSnapshot& State);
};
