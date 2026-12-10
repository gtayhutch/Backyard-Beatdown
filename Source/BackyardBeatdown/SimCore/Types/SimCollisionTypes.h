#pragma once

#include "../Math/FixedMath.h"

struct FSimCapsule
{
    FFixedVec3 Start{};
    FFixedVec3 End{};
    FFixed32 Radius{};
};

struct FSimSphere
{
    FFixedVec3 Center{};
    FFixed32 Radius{};
};

struct FHitboxDef
{
    int32 ActiveStartFrame = 0;
    int32 ActiveEndFrame = 0;
    uint8 HitID = 0;
    FSimCapsule LocalCapsule{};
};

struct FHurtboxProfile
{
    int32 Count = 0;
    FSimCapsule Capsules[4]{};
};

struct FHitEvent
{
    int32 AttackerIndex = 0;
    int32 DefenderIndex = 0;
    int32 MoveID = -1;
    uint8 HitID = 0;
    bool bIsSimultaneousTrade = false;
    FFixedVec3 ContactPoint{};
};

struct FFrameHits
{
    static constexpr int32 Capacity = 4;
    int32 Count = 0;
    FHitEvent Events[Capacity]{};
};

bool IntersectCapsuleCapsule(const FSimCapsule& A, const FSimCapsule& B, FFixedVec3& OutContactPoint);
bool IntersectCapsuleSphere(const FSimCapsule& Capsule, const FSimSphere& Sphere, FFixedVec3& OutContactPoint);
