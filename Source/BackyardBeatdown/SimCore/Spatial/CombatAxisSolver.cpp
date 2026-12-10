#include "CombatAxisSolver.h"

#include "../Types/SimTypes.h"

FCombatAxisFrame FCombatAxisSolver::BuildAxis(const FFixedVec2& Position, const FFixedVec2& OpponentPosition,
    const FFixedVec2& SavedForwardAxis)
{
    const FFixedVec2 Delta = OpponentPosition - Position;
    FCombatAxisFrame Axis;
    Axis.HorizontalDistance = Delta.Length();
    const bool bHasDirection = Axis.HorizontalDistance >= FFixed32::FromRaw(10);
    Axis.ForwardAxis = bHasDirection ? Delta.GetNormalizedSafe() : SavedForwardAxis;
    if (Axis.ForwardAxis == FFixedVec2{})
    {
        Axis.ForwardAxis.X = FFixed32::FromInt(1);
    }
    // UE's Z-up yaw rotates +X toward +Y, which is the fighter's right.
    Axis.RightAxis = {-Axis.ForwardAxis.Y, Axis.ForwardAxis.X};
    const FFixedVec2& Bearing = bHasDirection ? Delta : Axis.ForwardAxis;
    Axis.AngleToOpponentDeg = FFixedTrig::Atan2(Bearing.Y, Bearing.X);
    return Axis;
}

void FCombatAxisSolver::UpdateCameraReference(FMatchStateSnapshot& State)
{
    const FFixedVec2 Delta = State.Fighters[1].Position.GetXY() - State.Fighters[0].Position.GetXY();
    if (Delta.Length() < FFixed32::FromRaw(10))
    {
        return;
    }
    const FFixedVec2 Centerline = Delta.GetNormalizedSafe();
    State.CameraRightAxis = Centerline.Dot(State.CameraRightAxis) < FFixed32{} ? -Centerline : Centerline;
}

void FCombatAxisSolver::UpdateAxes(FMatchStateSnapshot& State, FCombatAxisFrame (&OutAxes)[2], uint8 FrozenMask)
{
    for (int32 Index = 0; Index < 2; ++Index)
    {
        FFighterSimState& Fighter = State.Fighters[Index];
        OutAxes[Index] = BuildAxis(Fighter.Position.GetXY(), State.Fighters[1 - Index].Position.GetXY(),
            Fighter.SavedForwardAxis);
        Fighter.SavedForwardAxis = OutAxes[Index].ForwardAxis;
        if ((FrozenMask & (1u << Index)) == 0 && !Fighter.bLockFacingYaw &&
            Fighter.SpatialMove != ESpatialMove::Sidestep && CanAutoFace(Fighter.CurrentState))
        {
            Fighter.FacingYaw = OutAxes[Index].AngleToOpponentDeg;
        }
    }
}
