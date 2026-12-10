#pragma once

#include "MovementSolver.h"
#include "StageWallTypes.h"

enum class EWallImpactType : uint8
{
    None, FlushWallSplat, ObliqueWallSlide
};

struct FBakedWallSegment
{
    FFixedVec2 Start{};
    FFixedVec2 End{};
    FFixedVec2 InwardNormal{};
    FFixed32 Length{};
    EWallProperty Property{};
};

struct FBakedStage
{
    static constexpr int32 MaxWallSegments = 16;

    bool bIsInfiniteStage = true;
    bool bHasBreakableFloor = false;
    FFixed32 FloorZ{};
    FFixedVec2 SpawnXY[2] = {{FFixed32::FromInt(-150), {}}, {FFixed32::FromInt(150), {}}};
    int32 WallCount = 0;
    FBakedWallSegment Walls[MaxWallSegments]{};
};

struct FWallProximityResult
{
    bool bNearWall = false;
    int32 SegmentIndex = -1;
    FFixed32 DistanceToWall = FFixed32::FromRaw(std::numeric_limits<int32>::max());
    FFixedVec2 WallInwardNormal{};
    EWallProperty Property{};
    EWallImpactType ImpactType = EWallImpactType::None;
};

struct FStageCollisionSolver
{
    static FFixed32 GetSignedWallDistance(const FBakedWallSegment& Wall, const FFixedVec2& Position);
    static bool ContainsCylinder(const FBakedStage& Stage, const FFixedVec2& Position, FFixed32 Radius, uint16 BrokenWallMask = 0);
    static void ResolveStageBounds(FMatchStateSnapshot& State, const FBakedStage& Stage, FFixed32 PushRadius);
    static FFixedVec2 ClampPositionXY(const FBakedStage& Stage, const FFixedVec2& Position, FFixed32 Radius, uint16 BrokenWallMask);
    static void ResolveWallPushTransfer(FMatchStateSnapshot& State, const FBakedStage& Stage,
        const FMovementConfig& Config, const FFixedVec2 (&BeforeReclamp)[2], const FFixedVec3 (&BeforeMovement)[2], uint8 FrozenMask = 0);
    static FWallProximityResult QueryWallProximity(const FBakedStage& Stage, const FFixedVec2& Pos,
        const FFixedVec2& KnockbackDir, FFixed32 PushRadius, uint16 BrokenWallMask = 0);
    static bool TryTriggerWallBreak(FMatchStateSnapshot& State, const FBakedStage& Stage, int32 SegmentIndex);
    static bool TryTriggerFloorBreak(FMatchStateSnapshot& State, const FBakedStage& Stage);
};
