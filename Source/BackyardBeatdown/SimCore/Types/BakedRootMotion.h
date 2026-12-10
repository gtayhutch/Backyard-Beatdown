#pragma once

#include "../Math/FixedMath.h"

struct FBakedRootMotionFrame
{
    FFixedVec3 DeltaPos{};
    FFixed32 DeltaYaw{};
};
