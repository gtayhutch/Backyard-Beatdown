#include "StageDataAsset.h"

#include "../SimCore/Spatial/StageCollisionSolver.h"

DEFINE_LOG_CATEGORY_STATIC(LogStageData, Log, All);

namespace
{
    // Limit authored coordinates to keep edge deltas and all fixed-point intermediates in range.
    constexpr double MaxStageCoordinate = 20000.0;

    bool IsSupportedCoordinate(double Value)
    {
        return FMath::IsFinite(Value) && FMath::Abs(Value) <= MaxStageCoordinate;
    }

    bool IsSupportedPoint(const FVector2D& Point)
    {
        return IsSupportedCoordinate(Point.X) && IsSupportedCoordinate(Point.Y);
    }

    FFixedVec2 BakePoint(const FVector2D& Point)
    {
        return {FFixed32::FromRaw(FMath::RoundToInt32(Point.X * kFixedScale)),
            FFixed32::FromRaw(FMath::RoundToInt32(Point.Y * kFixedScale))};
    }
}

bool UStageDataAsset::Bake(FBakedStage& OutStage) const
{
    const auto Reject = [this](const TCHAR* Reason)
    {
        UE_LOG(LogStageData, Error, TEXT("Stage '%s' failed to bake. %s"), *GetPathName(), Reason);
        return false;
    };
    if (!IsSupportedCoordinate(FloorZ) || !IsSupportedPoint(P1SpawnXY) || !IsSupportedPoint(P2SpawnXY))
    {
        return Reject(TEXT("Floor and spawn coordinates must be finite and within +/-20,000 cm."));
    }

    FBakedStage Candidate;
    Candidate.bIsInfiniteStage = bIsInfiniteStage;
    Candidate.bHasBreakableFloor = bHasBreakableFloor;
    Candidate.FloorZ = FFixed32::FromFloat(FloorZ);
    Candidate.SpawnXY[0] = BakePoint(P1SpawnXY);
    Candidate.SpawnXY[1] = BakePoint(P2SpawnXY);
    if (!bIsInfiniteStage)
    {
        const int32 Count = PolygonVertices.Num();
        if (Count < 3 || Count > FBakedStage::MaxWallSegments || SegmentProperties.Num() != Count)
        {
            return Reject(TEXT("A bounded stage requires 3 to 16 vertices and one wall property per edge."));
        }
        FFixedVec2 Vertices[FBakedStage::MaxWallSegments]{};
        for (int32 Index = 0; Index < Count; ++Index)
        {
            if (!IsSupportedPoint(PolygonVertices[Index]))
            {
                return Reject(TEXT("Polygon coordinates must be finite and within +/-20,000 cm."));
            }
            Vertices[Index] = BakePoint(PolygonVertices[Index]);
        }
        Candidate.WallCount = Count;
        for (int32 Index = 0; Index < Count; ++Index)
        {
            const int32 Next = (Index + 1) % Count;
            const FStageWallAuthoring AuthoredWall{PolygonVertices[Index], PolygonVertices[Next], SegmentProperties[Index]};
            if (AuthoredWall.Property > EWallProperty::BalconyBreak)
            {
                return Reject(TEXT("An edge has an invalid wall property."));
            }
            const FFixedVec2 Edge = Vertices[Next] - Vertices[Index];
            for (int32 Other = 0; Other < Count; ++Other)
            {
                if (Other == Index || Other == Next)
                {
                    continue;
                }
                const FFixedVec2 Delta = Vertices[Other] - Vertices[Index];
                const int64 Cross = int64{Edge.X.GetRawValue()} * Delta.Y.GetRawValue() -
                    int64{Edge.Y.GetRawValue()} * Delta.X.GetRawValue();
                if (Cross <= 0)
                {
                    return Reject(TEXT("Vertices must form a strictly convex counter-clockwise polygon in XY with distinct edges."));
                }
            }
            Candidate.Walls[Index] = {Vertices[Index], Vertices[Next],
                FFixedVec2{-Edge.Y, Edge.X}.GetNormalizedSafe(), Edge.Length(), AuthoredWall.Property};
        }
    }
    const FFixed32 Radius = FMovementConfig{}.PushRadius;
    if (!FStageCollisionSolver::ContainsCylinder(Candidate, Candidate.SpawnXY[0], Radius) ||
        !FStageCollisionSolver::ContainsCylinder(Candidate, Candidate.SpawnXY[1], Radius) ||
        (Candidate.SpawnXY[1] - Candidate.SpawnXY[0]).Length() < Radius * FFixed32::FromInt(2))
    {
        return Reject(TEXT("Spawn cylinders must fit inside the arena and leave at least 76 cm between fighter centers."));
    }

    OutStage = Candidate;
    return true;
}
