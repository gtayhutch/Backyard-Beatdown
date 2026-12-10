#include "MovementSolver.h"

#include "../Types/SimTypes.h"

namespace
{
    bool HasInput(uint16 Input, EMovementInput Button)
    {
        return (Input & static_cast<uint16>(Button)) != 0;
    }

    void SetMove(FFighterSimState& Fighter, ESpatialMove Move)
    {
        Fighter.SpatialMove = Move;
        Fighter.MoveTimer = 0;
    }

    void AdvanceMove(FFighterSimState& Fighter, const FCombatAxisFrame& Axis, const FMovementConfig& Config,
        uint16 Input)
    {
        const uint16 Pressed = Input & ~Fighter.PreviousMovementInput;
        Fighter.PreviousMovementInput = Input;
        const int32 StepDirection = HasInput(Input, EMovementInput::Right) - HasInput(Input, EMovementInput::Left);
        const int32 HeldForward = HasInput(Input, EMovementInput::Forward) - HasInput(Input, EMovementInput::Back);
        const bool bCrouch = HasInput(Input, EMovementInput::Crouch);
        const bool bBackdash = HasInput(Pressed, EMovementInput::Backdash);

        if (Fighter.Position.Z > Config.FloorZ || Fighter.SpatialMove == ESpatialMove::Jump)
        {
            return;
        }
        if (Fighter.SpatialMove == ESpatialMove::Backdash && Fighter.MoveTimer < Config.BackdashFrames)
        {
            if (Fighter.MoveTimer >= Config.BackdashCancelFrame && (bBackdash || bCrouch))
            {
                SetMove(Fighter, bBackdash ? ESpatialMove::Backdash : ESpatialMove::Crouch);
            }
            return;
        }
        if (Fighter.SpatialMove == ESpatialMove::DashForward)
        {
            if (Fighter.MoveTimer < Config.DashFrames)
            {
                return;
            }
            SetMove(Fighter, HeldForward > 0 ? ESpatialMove::Running : ESpatialMove::Neutral);
        }
        if (Fighter.SpatialMove == ESpatialMove::Sidestep)
        {
            if (Fighter.MoveTimer < Config.SidestepFrames)
            {
                return;
            }
            SetMove(Fighter, StepDirection == Fighter.OrbitSign ? ESpatialMove::Sidewalk : ESpatialMove::Neutral);
        }
        if (HasInput(Pressed, EMovementInput::Jump))
        {
            SetMove(Fighter, ESpatialMove::Jump);
            Fighter.Velocity.Z = Config.JumpZVelocity;
            const FFixed32 WalkSpeed = HeldForward > 0 ? Config.WalkForwardSpeed :
                HeldForward < 0 ? -Config.WalkBackSpeed : FFixed32{};
            Fighter.Velocity.SetXY(Axis.ForwardAxis * WalkSpeed);
        }
        else if (bBackdash)
        {
            SetMove(Fighter, ESpatialMove::Backdash);
        }
        else if (bCrouch)
        {
            if (Fighter.SpatialMove != ESpatialMove::Crouch)
            {
                SetMove(Fighter, ESpatialMove::Crouch);
            }
        }
        else if (HasInput(Pressed, EMovementInput::DashForward))
        {
            SetMove(Fighter, ESpatialMove::DashForward);
        }
        else if (StepDirection != 0)
        {
            if (Fighter.SpatialMove != ESpatialMove::Sidewalk || StepDirection != Fighter.OrbitSign)
            {
                SetMove(Fighter, ESpatialMove::Sidestep);
                Fighter.OrbitSign = static_cast<int8>(StepDirection);
                Fighter.OrbitRadius = FFixed32::Max(Axis.HorizontalDistance, Config.PushRadius * FFixed32::FromInt(2));
            }
        }
        else if (Fighter.SpatialMove != ESpatialMove::Running || HeldForward <= 0)
        {
            const ESpatialMove Move = HeldForward != 0 ? ESpatialMove::Walk : ESpatialMove::Neutral;
            if (Fighter.SpatialMove != Move)
            {
                SetMove(Fighter, Move);
            }
        }
    }

    FFixed32 InterpolateFrames(FFixed32 Start, FFixed32 End, int32 Frame, int32 Duration)
    {
        const FFixed32 Alpha = FFixed32::FromInt(Frame) / FFixed32::FromInt(Duration);
        return FFixed32::Lerp(Start, End, FFixed32::Clamp(Alpha, {}, FFixed32::FromInt(1)));
    }

    FFixedVec2 GetHorizontalVelocity(const FFighterSimState& Fighter, const FCombatAxisFrame& Axis,
        const FFixedVec2& OpponentPosition, const FMovementConfig& Config)
    {
        switch (Fighter.SpatialMove)
        {
        case ESpatialMove::Walk:
            return Axis.ForwardAxis * (HasInput(Fighter.PreviousMovementInput, EMovementInput::Forward) ?
                Config.WalkForwardSpeed : -Config.WalkBackSpeed);
        case ESpatialMove::DashForward:
            return Axis.ForwardAxis * (Fighter.MoveTimer < 3 ?
                InterpolateFrames(Config.WalkForwardSpeed, Config.DashPeakSpeed, Fighter.MoveTimer + 1, 3) :
                InterpolateFrames(Config.DashPeakSpeed, Config.RunSpeed, Fighter.MoveTimer - 2, Config.DashFrames - 3));
        case ESpatialMove::Running:
            return Axis.ForwardAxis * Config.RunSpeed;
        case ESpatialMove::Backdash:
            return Axis.ForwardAxis * -(Fighter.MoveTimer < 6 ? Config.BackdashPeakSpeed :
                InterpolateFrames(Config.BackdashPeakSpeed, Config.BackdashEndSpeed, Fighter.MoveTimer - 5, Config.BackdashFrames - 6));
        case ESpatialMove::Sidestep:
        case ESpatialMove::Sidewalk:
        {
            const FFixed32 Speed = Fighter.SpatialMove == ESpatialMove::Sidestep ? Config.SidestepSpeed : Config.SidewalkSpeed;
            const FFixedVec2 Position = Fighter.Position.GetXY();
            const FFixedVec2 Tangent = Axis.RightAxis * (Speed * FFixed32::FromInt(Fighter.OrbitSign));
            const FFixedVec2 Radial = Position - OpponentPosition + Tangent;
            const int32 Length = Radial.Length().GetRawValue();
            if (Length == 0)
            {
                return Tangent;
            }
            // Project the tangent advance onto the orbit in raw units to avoid accumulating unit-vector error.
            const int64 Radius = Fighter.OrbitRadius.GetRawValue();
            const FFixedVec2 OnOrbit{
                FFixed32::FromRaw(static_cast<int32>(Radial.X.GetRawValue() * Radius / Length)),
                FFixed32::FromRaw(static_cast<int32>(Radial.Y.GetRawValue() * Radius / Length))};
            return OpponentPosition + OnOrbit - Position;
        }
        case ESpatialMove::Jump:
            return Fighter.Velocity.GetXY();
        default:
            return {};
        }
    }
}

void FMovementSolver::StepMovement(FMatchStateSnapshot& State, const FFrameInputPair& Inputs,
    const FCombatAxisFrame (&Axes)[2], const FMovementConfig& Config, uint8 FrozenMask)
{
    const FFixedVec2 StartXY[2] = {State.Fighters[0].Position.GetXY(), State.Fighters[1].Position.GetXY()};
    for (int32 Index = 0; Index < 2; ++Index)
    {
        FFighterSimState& Fighter = State.Fighters[Index];
        if ((FrozenMask & (1u << Index)) != 0 || Fighter.CurrentState == EFighterState::WallSplat || Fighter.CurrentState == EFighterState::ThrowLocked)
        {
            continue;
        }
        AdvanceMove(Fighter, Axes[Index], Config, Inputs.PlayerInput[Index]);
        Fighter.Velocity.SetXY(GetHorizontalVelocity(Fighter, Axes[Index], StartXY[1 - Index], Config));
        Fighter.Position.SetXY(StartXY[Index] + Fighter.Velocity.GetXY());

        if (Fighter.SpatialMove == ESpatialMove::Jump || Fighter.Position.Z > Config.FloorZ)
        {
            Fighter.Position.Z += Fighter.Velocity.Z;
            Fighter.Velocity.Z -= Config.GravityZ;
            if (Fighter.Position.Z <= Config.FloorZ)
            {
                Fighter.Position.Z = Config.FloorZ;
                Fighter.Velocity.Z = {};
                SetMove(Fighter, ESpatialMove::Landing);
            }
        }
        if (Fighter.MoveTimer < std::numeric_limits<int32>::max())
        {
            ++Fighter.MoveTimer;
        }
    }
}

void FMovementSolver::ApplyAttackRootMotion(FMatchStateSnapshot& State, const FBakedMoveset (&Movesets)[2], uint8 FrozenMask)
{
    for (int32 Index = 0; Index < 2; ++Index)
    {
        FFighterSimState& Fighter = State.Fighters[Index];
        const FBakedMove* Move = Movesets[Index].GetMove(Fighter.ActiveMoveID);
        if ((FrozenMask & (1u << Index)) != 0 || !IsAttacking(Fighter.CurrentState) ||
            !Move || !Move->BakedRootMotionDeltas.IsValidIndex(Fighter.StateFrame))
        {
            continue;
        }
        const FBakedRootMotionFrame& Delta = Move->BakedRootMotionDeltas[Fighter.StateFrame];
        Fighter.Position.SetXY(Fighter.Position.GetXY() + Delta.DeltaPos.GetXY().RotateByDegrees(Fighter.FacingYaw));
        Fighter.Position.Z += Delta.DeltaPos.Z;
        Fighter.FacingYaw = FFixedTrig::NormalizeAngle180(Fighter.FacingYaw + Delta.DeltaYaw);
    }
}

FFixed32 FMovementSolver::GetPushOverlap(const FMatchStateSnapshot& State, const FMovementConfig& Config)
{
    const FFixedVec3& A = State.Fighters[0].Position;
    const FFixedVec3& B = State.Fighters[1].Position;
    if (FFixed32::Abs(A.Z - B.Z) >= Config.PushHeight)
    {
        return {};
    }
    return FFixed32::Max({}, Config.PushRadius * FFixed32::FromInt(2) - (B.GetXY() - A.GetXY()).Length());
}

void FMovementSolver::ResolvePushCylinders(FMatchStateSnapshot& State, const FMovementConfig& Config, uint8 FrozenMask)
{
    FFixedVec3& A = State.Fighters[0].Position;
    FFixedVec3& B = State.Fighters[1].Position;
    constexpr FFixed32 Half = FFixed32::FromRaw(500);
    for (int32 Pass = 0; Pass < 3; ++Pass)
    {
        const FFixed32 Overlap = GetPushOverlap(State, Config);
        if (Overlap == FFixed32{})
        {
            return;
        }
        const FFixedVec2 Forward = FCombatAxisSolver::BuildAxis(A.GetXY(), B.GetXY(), State.Fighters[0].SavedForwardAxis).ForwardAxis;
        // A few raw units absorb truncation in the final projection without opening a visible gap.
        const FFixedVec2 Offset = Forward * (Overlap * Half + FFixed32::FromRaw(3));
        if ((FrozenMask & 1) == 0)
        {
            A.SetXY(A.GetXY() - Offset * FFixed32::FromInt((FrozenMask & 2) != 0 ? 2 : 1));
        }
        if ((FrozenMask & 2) == 0)
        {
            B.SetXY(B.GetXY() + Offset * FFixed32::FromInt((FrozenMask & 1) != 0 ? 2 : 1));
        }
    }
}
