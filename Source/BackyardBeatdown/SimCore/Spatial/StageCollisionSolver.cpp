#include "StageCollisionSolver.h"

#include "../Types/SimTypes.h"

namespace
{
    constexpr FFixed32 ProjectionSlack = FFixed32::FromRaw(4);
    constexpr FFixed32 WallQueryMargin = FFixed32::FromInt(20);

    bool IsBroken(uint16 BrokenWallMask, int32 Index)
    {
        return (BrokenWallMask & (1u << Index)) != 0;
    }

    int64 RawDot(const FFixedVec2& A, const FFixedVec2& B)
    {
        return int64{A.X.GetRawValue()} * B.X.GetRawValue() + int64{A.Y.GetRawValue()} * B.Y.GetRawValue();
    }

    int64 RawCross(const FFixedVec2& A, const FFixedVec2& B)
    {
        return int64{A.X.GetRawValue()} * B.Y.GetRawValue() - int64{A.Y.GetRawValue()} * B.X.GetRawValue();
    }

    FFixed32 DistanceToSegment(const FBakedWallSegment& Wall, const FFixedVec2& Position)
    {
        const FFixedVec2 Edge = Wall.End - Wall.Start;
        const FFixedVec2 Delta = Position - Wall.Start;
        const int64 Projection = RawDot(Delta, Edge);
        if (Projection <= 0)
        {
            return Delta.Length();
        }
        if (Projection >= Edge.LengthSquared64())
        {
            return (Position - Wall.End).Length();
        }

        const int64 Distance = RawCross(Edge, Delta) / Wall.Length.GetRawValue();
        constexpr int64 MaxRaw = std::numeric_limits<int32>::max();
        const int64 Magnitude = Distance < 0 ? -Distance : Distance;
        return FFixed32::FromRaw(static_cast<int32>(Magnitude > MaxRaw ? MaxRaw : Magnitude));
    }

    FFixedVec2 ClampAgainstWall(const FBakedWallSegment& Wall, const FFixedVec2& Position, FFixed32 Deficit)
    {
        const FFixedVec2 Normal = Wall.InwardNormal;
        return Position + Normal * ((Deficit + ProjectionSlack) / Normal.Dot(Normal));
    }

    FFixedVec2 ResolveCorner(const FBakedStage& Stage, const FFixedVec2& Position, const FFixedVec2& Projected,
        FFixed32 Radius, uint16 Mask)
    {
        FFixedVec2 Closest = Projected;
        int64 ClosestDistance = FStageCollisionSolver::ContainsCylinder(Stage, Projected, Radius, Mask) ?
            (Projected - Position).LengthSquared64() : std::numeric_limits<int64>::max();
        const auto Consider = [&](const FFixedVec2& Candidate)
        {
            const int64 Distance = (Candidate - Position).LengthSquared64();
            if (Distance < ClosestDistance && FStageCollisionSolver::ContainsCylinder(Stage, Candidate, Radius, Mask))
            {
                Closest = Candidate;
                ClosestDistance = Distance;
            }
        };
        for (int32 A = 0; A < Stage.WallCount; ++A)
        {
            if (IsBroken(Mask, A))
            {
                continue;
            }
            const FBakedWallSegment& WallA = Stage.Walls[A];
            const FFixedVec2 NormalA = WallA.InwardNormal;
            const FFixed32 Deficit = Radius - FStageCollisionSolver::GetSignedWallDistance(WallA, Position);
            if (Deficit > FFixed32{})
            {
                Consider(ClampAgainstWall(WallA, Position, Deficit));
            }
            const int64 DeficitA = (Deficit + ProjectionSlack).GetRawValue();
            for (int32 B = A + 1; B < Stage.WallCount; ++B)
            {
                if (IsBroken(Mask, B))
                {
                    continue;
                }
                const FBakedWallSegment& WallB = Stage.Walls[B];
                const FFixedVec2 NormalB = WallB.InwardNormal;
                const int64 Determinant = RawCross(NormalA, NormalB);
                if (Determinant == 0)
                {
                    continue;
                }
                const int64 DeficitB = (Radius + ProjectionSlack -
                    FStageCollisionSolver::GetSignedWallDistance(WallB, Position)).GetRawValue();
                const int64 X = (DeficitA * NormalB.Y.GetRawValue() - DeficitB * NormalA.Y.GetRawValue()) *
                    kFixedScale / Determinant + Position.X.GetRawValue();
                const int64 Y = (DeficitB * NormalA.X.GetRawValue() - DeficitA * NormalB.X.GetRawValue()) *
                    kFixedScale / Determinant + Position.Y.GetRawValue();
                constexpr int64 MinRaw = std::numeric_limits<int32>::min();
                constexpr int64 MaxRaw = std::numeric_limits<int32>::max();
                if (X < MinRaw || X > MaxRaw || Y < MinRaw || Y > MaxRaw)
                {
                    continue;
                }
                Consider({FFixed32::FromRaw(static_cast<int32>(X)), FFixed32::FromRaw(static_cast<int32>(Y))});
            }
        }
        return Closest;
    }

    FFixedVec2 ClampXY(const FBakedStage& Stage, FFixedVec2 Position, FFixed32 Radius, uint16 Mask)
    {
        if (Stage.bIsInfiniteStage)
        {
            return Position;
        }
        const FFixedVec2 Original = Position;
        uint16 TouchedWalls = 0;
        for (int32 Pass = 0; Pass < 3; ++Pass)
        {
            bool bClamped = false;
            for (int32 Index = 0; Index < Stage.WallCount; ++Index)
            {
                if (IsBroken(Mask, Index))
                {
                    continue;
                }
                const FBakedWallSegment& Wall = Stage.Walls[Index];
                const FFixed32 Deficit = Radius - FStageCollisionSolver::GetSignedWallDistance(Wall, Position);
                if (Deficit > FFixed32{})
                {
                    Position = ClampAgainstWall(Wall, Position, Deficit);
                    TouchedWalls |= static_cast<uint16>(1u << Index);
                    bClamped = true;
                }
            }
            if (!bClamped)
            {
                break;
            }
        }
        // Two walls can leave an order-dependent offset or converge slowly at an acute corner.
        const bool bOneWallOrFewer = (TouchedWalls & (TouchedWalls - 1)) == 0;
        return bOneWallOrFewer && FStageCollisionSolver::ContainsCylinder(Stage, Position, Radius, Mask) ? Position :
            ResolveCorner(Stage, Original, Position, Radius, Mask);
    }
}

FFixed32 FStageCollisionSolver::GetSignedWallDistance(const FBakedWallSegment& Wall, const FFixedVec2& Position)
{
    return (Position - Wall.Start).Dot(Wall.InwardNormal);
}

bool FStageCollisionSolver::ContainsCylinder(const FBakedStage& Stage, const FFixedVec2& Position, FFixed32 Radius, uint16 BrokenWallMask)
{
    if (!Stage.bIsInfiniteStage)
    {
        for (int32 Index = 0; Index < Stage.WallCount; ++Index)
        {
            if (!IsBroken(BrokenWallMask, Index) && GetSignedWallDistance(Stage.Walls[Index], Position) < Radius)
            {
                return false;
            }
        }
    }
    return true;
}

FFixedVec2 FStageCollisionSolver::ClampPositionXY(const FBakedStage& Stage, const FFixedVec2& Position, FFixed32 Radius, uint16 BrokenWallMask)
{
    return ClampXY(Stage, Position, Radius, BrokenWallMask);
}

void FStageCollisionSolver::ResolveStageBounds(FMatchStateSnapshot& State, const FBakedStage& Stage, FFixed32 PushRadius)
{
    for (FFighterSimState& Fighter : State.Fighters)
    {
        Fighter.Position.SetXY(ClampXY(Stage, Fighter.Position.GetXY(), PushRadius, State.BrokenWallMask));
        if (Fighter.Position.Z < Stage.FloorZ)
        {
            Fighter.Position.Z = Stage.FloorZ;
            Fighter.Velocity.Z = FFixed32::Max(Fighter.Velocity.Z, {});
        }
    }
}

void FStageCollisionSolver::ResolveWallPushTransfer(FMatchStateSnapshot& State, const FBakedStage& Stage,
    const FMovementConfig& Config, const FFixedVec2 (&BeforeReclamp)[2], const FFixedVec3 (&BeforeMovement)[2], uint8 FrozenMask)
{
    const FFixed32 InitialOverlap = FMovementSolver::GetPushOverlap(State, Config);
    if (InitialOverlap == FFixed32{})
    {
        return;
    }

    FFighterSimState& A = State.Fighters[0];
    FFighterSimState& B = State.Fighters[1];
    const FFixedVec2 Axis = FCombatAxisSolver::BuildAxis(A.Position.GetXY(), B.Position.GetXY(), A.SavedForwardAxis).ForwardAxis;
    const FFixed32 ClampA = (A.Position.GetXY() - BeforeReclamp[0]).Dot(Axis);
    const FFixed32 ClampB = (BeforeReclamp[1] - B.Position.GetXY()).Dot(Axis);
    const int32 FreeFighter = ClampB >= ClampA ? 0 : 1;
    for (int32 Pass = 0; Pass < 4; ++Pass)
    {
        const FFixed32 Overlap = FMovementSolver::GetPushOverlap(State, Config);
        if (Overlap == FFixed32{})
        {
            break;
        }
        const FFixedVec2 Forward = FCombatAxisSolver::BuildAxis(A.Position.GetXY(), B.Position.GetXY(), Axis).ForwardAxis;
        const int32 Index = (FreeFighter + Pass) % 2;
        if (FrozenMask & (1u << Index))
        {
            continue;
        }
        FFighterSimState& Fighter = State.Fighters[Index];
        const FFixedVec2 Away = Index == 0 ? -Forward : Forward;
        const FFixedVec2 Target = Fighter.Position.GetXY() + Away * (Overlap + ProjectionSlack);
        Fighter.Position.SetXY(ClampXY(Stage, Target, Config.PushRadius, State.BrokenWallMask));
    }

    constexpr FFixed32 ContactRounding = FFixed32::FromRaw(2);
    const FFixedVec2 ResolvedA = A.Position.GetXY();
    const FFixedVec2 ResolvedB = B.Position.GetXY();
    const FFixedVec2 PreviousA = BeforeMovement[0].GetXY();
    const FFixedVec2 PreviousB = BeforeMovement[1].GetXY();
    if ((ResolvedA - PreviousA).Length() <= ContactRounding && (ResolvedB - PreviousB).Length() <= ContactRounding &&
        (PreviousB - PreviousA).Length() >= Config.PushRadius * FFixed32::FromInt(2))
    {
        // Preserve stationary wall contact when both displacements are within fixed-point rounding.
        A.Position.SetXY(PreviousA);
        B.Position.SetXY(PreviousB);
    }
    else if (FMovementSolver::GetPushOverlap(State, Config) > FFixed32{})
    {
        // If neither fighter has room to yield along the centerline, keep the last valid spacing.
        A.Position.SetXY(BeforeMovement[0].GetXY());
        B.Position.SetXY(BeforeMovement[1].GetXY());
        if (FMovementSolver::GetPushOverlap(State, Config) > FFixed32{})
        {
            // Landing into a blocked space also needs the previous frame's vertical clearance.
            A.Position = BeforeMovement[0];
            B.Position = BeforeMovement[1];
        }
    }
}

FWallProximityResult FStageCollisionSolver::QueryWallProximity(const FBakedStage& Stage, const FFixedVec2& Pos,
    const FFixedVec2& KnockbackDir, FFixed32 PushRadius, uint16 BrokenWallMask)
{
    FWallProximityResult Result;
    if (Stage.bIsInfiniteStage)
    {
        return Result;
    }
    const FFixedVec2 NormKnockback = KnockbackDir.GetNormalizedSafe();
    const FFixed32 MaxNearDist = PushRadius + WallQueryMargin;
    FWallProximityResult BestAligned;
    FFixed32 BestAlignment;
    for (int32 Index = 0; Index < Stage.WallCount; ++Index)
    {
        if (IsBroken(BrokenWallMask, Index))
        {
            continue;
        }
        const FBakedWallSegment& Wall = Stage.Walls[Index];
        const FFixed32 Distance = DistanceToSegment(Wall, Pos);
        if (Result.SegmentIndex == -1 || Distance < Result.DistanceToWall)
        {
            Result.SegmentIndex = Index;
            Result.DistanceToWall = Distance;
            Result.WallInwardNormal = Wall.InwardNormal;
            Result.Property = Wall.Property;
        }
        if (Distance <= MaxNearDist)
        {
            const FFixed32 Alignment = NormKnockback.Dot(-Wall.InwardNormal);
            if (Alignment > FFixed32{} && (BestAligned.SegmentIndex == -1 || Alignment > BestAlignment ||
                (Alignment == BestAlignment && Distance < BestAligned.DistanceToWall)))
            {
                BestAligned.SegmentIndex = Index;
                BestAligned.DistanceToWall = Distance;
                BestAligned.WallInwardNormal = Wall.InwardNormal;
                BestAligned.Property = Wall.Property;
                BestAlignment = Alignment;
            }
        }
    }
    if (BestAligned.SegmentIndex != -1)
    {
        Result = BestAligned;
    }
    Result.bNearWall = Result.SegmentIndex != -1 && Result.DistanceToWall <= MaxNearDist;
    if (Result.bNearWall)
    {
        const FFixed32 Alignment = NormKnockback.Dot(-Result.WallInwardNormal);
        if (Alignment > FFixed32{})
        {
            Result.ImpactType = Alignment >= FFixed32::FromRaw(707) ?
                EWallImpactType::FlushWallSplat : EWallImpactType::ObliqueWallSlide;
        }
    }
    return Result;
}

bool FStageCollisionSolver::TryTriggerWallBreak(FMatchStateSnapshot& State, const FBakedStage& Stage, int32 SegmentIndex)
{
    if (Stage.bIsInfiniteStage || SegmentIndex < 0 || SegmentIndex >= Stage.WallCount || IsBroken(State.BrokenWallMask, SegmentIndex))
    {
        return false;
    }
    const EWallProperty Property = Stage.Walls[SegmentIndex].Property;
    if (Property != EWallProperty::BreakableWall && Property != EWallProperty::BalconyBreak)
    {
        return false;
    }
    State.BrokenWallMask |= static_cast<uint16>(1u << SegmentIndex);
    return true;
}

bool FStageCollisionSolver::TryTriggerFloorBreak(FMatchStateSnapshot& State, const FBakedStage& Stage)
{
    if (!Stage.bHasBreakableFloor || State.FloorBreakCount == std::numeric_limits<uint8>::max())
    {
        return false;
    }
    ++State.FloorBreakCount;
    return true;
}
