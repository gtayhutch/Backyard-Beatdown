#include "FighterStateMachine.h"

#include "MoveRouter.h"
#include "../Types/SimTypes.h"

namespace
{
    constexpr uint16 MoveBit(EMovementInput Bit) { return static_cast<uint16>(Bit); }

    void SetState(FFighterSimState& Fighter, EFighterState State)
    {
        if (Fighter.CurrentState != State)
        {
            Fighter.CurrentState = State;
            Fighter.StateFrame = 0;
        }
    }

    void ClearMove(FFighterSimState& Fighter)
    {
        Fighter.ActiveMoveID = -1;
        Fighter.ActiveThrowID = -1;
        Fighter.QueuedStringMoveID = -1;
        Fighter.QueuedStringExecuteFrame = -1;
        Fighter.LandedHitIDMask = 0;
        Fighter.ActiveWakeupOption = EWakeupOption::None;
        Fighter.WakeupVelocity = {};
        Fighter.bIsInvulnerableToStrikes = false;
        Fighter.bIsInvulnerableToThrows = false;
        Fighter.bUsingRageArt = false;
    }

    void StopMovement(FFighterSimState& Fighter)
    {
        Fighter.SpatialMove = ESpatialMove::Neutral;
        Fighter.MoveTimer = 0;
        Fighter.Velocity = {};
        Fighter.ForwardRunFrames = 0;
    }

    void StartAttack(FFighterSimState& Fighter, const FBakedMove& Move)
    {
        ClearMove(Fighter);
        StopMovement(Fighter);
        Fighter.ActiveMoveID = Move.MoveID;
        Fighter.ActiveStanceID = 0;
        Fighter.WhileStandingTimer = 0;
        Fighter.CurrentState = Move.StartupFrames > 0 ? EFighterState::AttackStartup : EFighterState::AttackActive;
        Fighter.StateFrame = 0;
    }

    void EnterReaction(FFighterSimState& Fighter, EFighterState State, int32 Frames)
    {
        ClearMove(Fighter);
        StopMovement(Fighter);
        Fighter.CurrentState = State;
        Fighter.StateFrame = 0;
        Fighter.StunRemainingFrames = Frames > 0 ? Frames : 1;
        Fighter.ActiveStanceID = 0;
        Fighter.WhileStandingTimer = 0;
    }

    EEntryContext EntryContext(const FFighterSimState& Fighter)
    {
        if (Fighter.bIsBackturned)
        {
            return EEntryContext::Backturned;
        }
        switch (Fighter.CurrentState)
        {
        case EFighterState::FullCrouch: return EEntryContext::FullCrouch;
        case EFighterState::WhileStandingWindow: return EEntryContext::WhileStanding;
        case EFighterState::SidestepLeft:
        case EFighterState::SidestepRight:
        case EFighterState::SidewalkLeft:
        case EFighterState::SidewalkRight: return EEntryContext::Sidestep;
        case EFighterState::WhileRunning:
            return Fighter.ForwardRunFrames >= 18 ? EEntryContext::WhileRunning : EEntryContext::Standing;
        case EFighterState::Stance: return EEntryContext::Stance;
        default: return EEntryContext::Standing;
        }
    }

    bool AdvanceAttack(FFighterSimState& Fighter, const FBakedMoveset& Moveset)
    {
        const FBakedMove* Move = Moveset.GetMove(Fighter.ActiveMoveID);
        if (!Move)
        {
            ClearMove(Fighter);
            SetState(Fighter, EFighterState::Idle);
            return false;
        }

        FFighterStateMachine::BufferStringFollowup(Fighter, Moveset);
        if (Fighter.QueuedStringMoveID >= 0 && Fighter.StateFrame >= Fighter.QueuedStringExecuteFrame)
        {
            if (const FBakedMove* Followup = Moveset.GetMove(Fighter.QueuedStringMoveID))
            {
                StartAttack(Fighter, *Followup);
                return true;
            }
        }
        if (Fighter.StateFrame < Move->TotalFrames())
        {
            // All three attack phases share the absolute move frame for branch and hitbox timing.
            Fighter.CurrentState = Fighter.StateFrame < Move->StartupFrames ? EFighterState::AttackStartup :
                Fighter.StateFrame < Move->StartupFrames + Move->ActiveFrames ? EFighterState::AttackActive :
                EFighterState::AttackRecovery;
            return true;
        }
        ClearMove(Fighter);
        Fighter.ActiveStanceID = Move->ExitToStanceID;
        SetState(Fighter, Fighter.ActiveStanceID != 0 ? EFighterState::Stance :
            Move->bEndsInFullCrouch ? EFighterState::FullCrouch : EFighterState::Idle);
        return false;
    }

    bool IsSideMove(ESpatialMove Move)
    {
        return Move == ESpatialMove::Sidestep || Move == ESpatialMove::Sidewalk;
    }
}

uint16 FFighterStateMachine::TickFighter(FFighterSimState& Fighter, const FBakedMoveset& Moveset,
    const FCombatAxisFrame& Axis, uint16 MovementInput)
{
    if (Fighter.StateFrame < std::numeric_limits<int32>::max())
    {
        ++Fighter.StateFrame;
    }
    const FFixed32 YawDifference = FFixed32::Abs(FFixedTrig::NormalizeAngle180(Fighter.FacingYaw - Axis.AngleToOpponentDeg));
    Fighter.bIsBackturned = (Fighter.bLockFacingYaw || !CanAutoFace(Fighter.CurrentState)) && YawDifference > FFixed32::FromInt(110);

    if (IsAttacking(Fighter.CurrentState) && AdvanceAttack(Fighter, Moveset))
    {
        return 0;
    }
    if (Fighter.StunRemainingFrames > 0)
    {
        if (--Fighter.StunRemainingFrames > 0 || Fighter.CurrentState == EFighterState::WallSplat)
        {
            return 0;
        }
        SetState(Fighter, Fighter.CurrentState == EFighterState::BlockstunLow ? EFighterState::FullCrouch : EFighterState::Idle);
    }
    if (!IsActionable(Fighter.CurrentState))
    {
        return Fighter.CurrentState == EFighterState::Backdash ? MovementInput : 0;
    }

    const ENumpadDir Direction = Fighter.InputBuffer.GetFrame().NumpadDir;
    const bool bDown = static_cast<uint8>(Direction) <= 3;
    const bool bCrouch = (MovementInput & MoveBit(EMovementInput::Crouch)) != 0;
    if (Fighter.CurrentState == EFighterState::WhileStandingWindow)
    {
        if (Fighter.WhileStandingTimer > 0 && --Fighter.WhileStandingTimer == 0)
        {
            SetState(Fighter, EFighterState::Idle);
        }
    }
    if (Fighter.CurrentState == EFighterState::FullCrouch && Fighter.StateFrame > 0 && !bDown)
    {
        SetState(Fighter, EFighterState::WhileStandingWindow);
        Fighter.WhileStandingTimer = 7;
        MovementInput &= ~(MoveBit(EMovementInput::Left) | MoveBit(EMovementInput::Right));
    }
    else if (Fighter.CurrentState == EFighterState::CrouchTransition)
    {
        if (!bCrouch)
        {
            SetState(Fighter, EFighterState::Idle);
        }
        else if (Fighter.StateFrame >= 4)
        {
            SetState(Fighter, EFighterState::FullCrouch);
        }
    }
    else if (bCrouch && Fighter.CurrentState != EFighterState::FullCrouch && !IsSideMove(Fighter.SpatialMove))
    {
        Fighter.WhileStandingTimer = 0;
        SetState(Fighter, EFighterState::CrouchTransition);
    }

    const uint16 RageBit = InputBit(EInputBit::Rage);
    if (Fighter.bCanUseRageArt && (Fighter.InputBuffer.GetFrame().RawMask & RageBit) &&
        !(Fighter.InputBuffer.GetFrame(1).RawMask & RageBit))
    {
        for (int32 ID = 0; ID < Moveset.Num(); ++ID)
        {
            const FBakedMove& Move = *Moveset.GetMove(ID);
            if (Move.bIsHeatEngager)
            {
                StartAttack(Fighter, Move);
                Fighter.bUsingRageArt = Fighter.bRageArtUsedThisRound = true;
                Fighter.bCanUseRageArt = false;
                Fighter.InputBuffer.ConsumeBufferedAction();
                return 0;
            }
        }
    }
    const FMoveRouteContext Context{EntryContext(Fighter), Fighter.ActiveStanceID, -1, Fighter.StateFrame};
    const FMoveRouteResult Route = FMoveRouter::ResolveMove(Moveset, Context, Fighter.InputBuffer);
    if (const FBakedMove* Move = Moveset.GetMove(Route.MoveID))
    {
        StartAttack(Fighter, *Move);
        Fighter.InputBuffer.ConsumeBufferedAction();
        return 0;
    }
    return MovementInput;
}

void FFighterStateMachine::FinishMovement(FFighterSimState& Fighter)
{
    const ESpatialMove Move = Fighter.SpatialMove;
    if (Move == ESpatialMove::DashForward || Move == ESpatialMove::Running)
    {
        if (Fighter.ForwardRunFrames < std::numeric_limits<int32>::max())
        {
            ++Fighter.ForwardRunFrames;
        }
    }
    else
    {
        Fighter.ForwardRunFrames = 0;
    }

    const EFighterState State = Fighter.CurrentState;
    if (Move == ESpatialMove::Landing && IsAirborne(State))
    {
        SetState(Fighter, State == EFighterState::Jump ? EFighterState::Idle : EFighterState::Grounded);
        return;
    }
    if (!IsActionable(State) && State != EFighterState::Backdash)
    {
        return;
    }
    if (State == EFighterState::CrouchTransition || State == EFighterState::FullCrouch ||
        State == EFighterState::WhileStandingWindow || State == EFighterState::Stance)
    {
        if (Move == ESpatialMove::Neutral || Move == ESpatialMove::Crouch || Move == ESpatialMove::Walk)
        {
            return;
        }
        Fighter.WhileStandingTimer = 0;
        Fighter.ActiveStanceID = 0;
    }

    EFighterState Next = EFighterState::Idle;
    switch (Move)
    {
    case ESpatialMove::Walk:
        Next = Fighter.PreviousMovementInput & MoveBit(EMovementInput::Forward) ? EFighterState::WalkForward : EFighterState::WalkBackward;
        break;
    case ESpatialMove::DashForward: Next = EFighterState::DashForward; break;
    case ESpatialMove::Running: Next = EFighterState::WhileRunning; break;
    case ESpatialMove::Backdash: Next = EFighterState::Backdash; break;
    case ESpatialMove::Sidestep: Next = Fighter.OrbitSign > 0 ? EFighterState::SidestepRight : EFighterState::SidestepLeft; break;
    case ESpatialMove::Sidewalk: Next = Fighter.OrbitSign > 0 ? EFighterState::SidewalkRight : EFighterState::SidewalkLeft; break;
    case ESpatialMove::Crouch: Next = EFighterState::CrouchTransition; break;
    case ESpatialMove::Jump: Next = EFighterState::Jump; break;
    default: break;
    }
    SetState(Fighter, Next);
}

void FFighterStateMachine::BufferStringFollowup(FFighterSimState& Fighter, const FBakedMoveset& Moveset)
{
    if (!IsAttacking(Fighter.CurrentState) || Fighter.ActiveMoveID < 0 || Fighter.QueuedStringMoveID >= 0)
    {
        return;
    }
    const FMoveRouteContext Context{EntryContext(Fighter), Fighter.ActiveStanceID, Fighter.ActiveMoveID, Fighter.StateFrame};
    const FMoveRouteResult Route = FMoveRouter::ResolveMove(Moveset, Context, Fighter.InputBuffer);
    if (Route.MoveID >= 0)
    {
        Fighter.QueuedStringMoveID = Route.MoveID;
        Fighter.QueuedStringExecuteFrame = Route.BranchExecuteFrame;
        Fighter.InputBuffer.ConsumeBufferedAction();
    }
}

void FFighterStateMachine::StartBakedMove(FFighterSimState& Fighter, const FBakedMove& Move)
{
    Fighter.ConsecutiveOTGHits = 0;
    StartAttack(Fighter, Move);
}

void FFighterStateMachine::EnterHitstun(FFighterSimState& Fighter, int32 Frames, bool bCounterHit)
{
    EnterReaction(Fighter, bCounterHit ? EFighterState::CounterHitStun : EFighterState::Hitstun, Frames);
}

void FFighterStateMachine::EnterBlockstun(FFighterSimState& Fighter, int32 Frames, bool bLow)
{
    EnterReaction(Fighter, bLow ? EFighterState::BlockstunLow : EFighterState::BlockstunHighMid, Frames);
}

void FFighterStateMachine::EnterLaunch(FFighterSimState& Fighter, const FFixedVec3& Velocity)
{
    EnterReaction(Fighter, EFighterState::AirborneLaunch, 1);
    Fighter.StunRemainingFrames = 0;
    Fighter.Velocity = Velocity;
    Fighter.SpatialMove = ESpatialMove::Jump;
    Fighter.GroundOrientation = EGroundedOrientation::FaceUpFeetToward;
}
