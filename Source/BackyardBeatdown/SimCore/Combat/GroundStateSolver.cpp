#include "GroundStateSolver.h"

#include "FighterStateMachine.h"
#include "../Types/SimTypes.h"
#include "Math/UnrealMathUtility.h"

namespace
{
    constexpr int32 TechRollFrames = 18;
    constexpr int32 TechInvulnerabilityFrames = 15;
    constexpr int32 TechWindowFrames = 6;
    constexpr int32 ImpactRecoveryFrames = 16;

    bool IsTech(EWakeupOption Option)
    {
        return Option == EWakeupOption::TechRollLeft || Option == EWakeupOption::TechRollRight;
    }

    void EndWakeup(FFighterSimState& Fighter, const FCombatAxisFrame& Axis)
    {
        Fighter.CurrentState = EFighterState::Idle;
        Fighter.StateFrame = 0;
        Fighter.FacingYaw = Axis.AngleToOpponentDeg;
        Fighter.ActiveWakeupOption = EWakeupOption::None;
        Fighter.WakeupVelocity = {};
        Fighter.bIsInvulnerableToStrikes = false;
        Fighter.bIsInvulnerableToThrows = false;
        Fighter.ConsecutiveOTGHits = 0;
        Fighter.bImpactTechWindow = false;
    }

    void BeginWakeup(FFighterSimState& Fighter, EWakeupOption Option, const FFixedVec2& Velocity)
    {
        Fighter.CurrentState = EFighterState::Wakeup;
        Fighter.StateFrame = 0;
        Fighter.ActiveWakeupOption = Option;
        Fighter.WakeupVelocity = Velocity;
        Fighter.HitPushVelocity = {};
        Fighter.bImpactTechWindow = false;
        Fighter.bIsInvulnerableToStrikes = IsTech(Option);
        Fighter.bIsInvulnerableToThrows = IsTech(Option);
        Fighter.InputBuffer.ConsumeBufferedAction();
    }

    bool AcceptTech(FFighterSimState& Fighter, const FCombatAxisFrame& Axis, int32 Lookback)
    {
        for (int32 Age = 0; Age <= Lookback; ++Age)
        {
            const uint8 Buttons = Fighter.InputBuffer.GetFrame(Age).NewlyPressedButtons;
            if (Buttons != 0)
            {
                const bool bLeft = (Buttons & 3) != 0;
                BeginWakeup(Fighter, bLeft ? EWakeupOption::TechRollLeft : EWakeupOption::TechRollRight,
                    Axis.RightAxis * FFixed32::FromInt(bLeft ? -5 : 5));
                return true;
            }
        }
        return false;
    }

    int32 WakeupDuration(EWakeupOption Option)
    {
        if (IsTech(Option)) { return TechRollFrames; }
        switch (Option)
        {
        case EWakeupOption::QuickStand: return 12;
        case EWakeupOption::BackRoll: return 22;
        default: return 20;
        }
    }
}

void FGroundStateSolver::EnterGrounded(FFighterSimState& Fighter, EGroundedOrientation Orientation, FFixed32 FloorZ, bool bTechWindow)
{
    FFighterStateMachine::EnterHitstun(Fighter, 1);
    Fighter.StunRemainingFrames = 0;
    Fighter.CurrentState = EFighterState::Grounded;
    Fighter.StateFrame = 0;
    Fighter.Position.Z = FloorZ;
    Fighter.HitPushVelocity = {};
    Fighter.ComboState = {};
    Fighter.GroundOrientation = Orientation;
    Fighter.GroundImpactTimer = ImpactRecoveryFrames;
    Fighter.bImpactTechWindow = bTechWindow;
}

void FGroundStateSolver::OnLanded(FFighterSimState& Fighter, const FCombatAxisFrame& Axis, FFixed32 FloorZ)
{
    const bool bAlive = Fighter.Health > 0;
    EnterGrounded(Fighter, Fighter.GroundOrientation, FloorZ, bAlive);
    if (bAlive)
    {
        AcceptTech(Fighter, Axis, 5);
    }
}

int32 FGroundStateSolver::GetWakeupDuration(EWakeupOption Option)
{
    return WakeupDuration(Option);
}

bool FGroundStateSolver::TickFighter(FFighterSimState& Fighter, const FBakedMoveset& Moveset, const FCombatAxisFrame& Axis,
    bool bActOnWakeupExit)
{
    if (Fighter.CurrentState == EFighterState::Wakeup)
    {
        ++Fighter.StateFrame;
        if (Fighter.StateFrame >= WakeupDuration(Fighter.ActiveWakeupOption))
        {
            EndWakeup(Fighter, Axis);
            return !bActOnWakeupExit;
        }
        const bool bInvulnerable = IsTech(Fighter.ActiveWakeupOption) && Fighter.StateFrame < TechInvulnerabilityFrames;
        Fighter.bIsInvulnerableToStrikes = bInvulnerable;
        Fighter.bIsInvulnerableToThrows = bInvulnerable;
        return true;
    }
    if (Fighter.CurrentState != EFighterState::Grounded)
    {
        return false;
    }

    Fighter.StateFrame += Fighter.StateFrame < MAX_int32;
    Fighter.GroundImpactTimer = FMath::Max(0, Fighter.GroundImpactTimer - 1);
    if (Fighter.Health <= 0)
    {
        Fighter.bImpactTechWindow = false;
        return true;
    }
    if (Fighter.bImpactTechWindow)
    {
        Fighter.bImpactTechWindow = Fighter.StateFrame < TechWindowFrames;
        if (Fighter.bImpactTechWindow && AcceptTech(Fighter, Axis, 0))
        {
            return true;
        }
    }
    if (Fighter.GroundImpactTimer > 0)
    {
        return true;
    }

    const FSimInputFrame& Frame = Fighter.InputBuffer.GetFrame();
    const uint8 Buttons = Fighter.InputBuffer.LastCombinedButtons;
    const bool bDown = static_cast<uint8>(Frame.NumpadDir) <= 3;
    if ((Buttons & 0xC) == 0xC)
    {
        if (Fighter.GroundOrientation == EGroundedOrientation::FaceUpFeetToward)
        {
            const FBakedMove* Spring = Moveset.GetWakeupMove(EWakeupOption::SpringKick);
            if (Spring)
            {
                FFighterStateMachine::StartBakedMove(Fighter, *Spring);
                Fighter.ActiveWakeupOption = EWakeupOption::SpringKick;
                Fighter.SpatialMove = ESpatialMove::Jump;
                Fighter.Velocity.SetXY(Axis.ForwardAxis * FFixed32::FromInt(4));
                Fighter.Velocity.Z = FFixed32::FromInt(8);
                Fighter.InputBuffer.ConsumeBufferedAction();
            }
        }
        return true;
    }
    if ((Buttons & 0xC) != 0)
    {
        const EWakeupOption Kick = bDown ? EWakeupOption::AnkleKick :
            (Buttons & 4) ? EWakeupOption::WakeupLowKick : EWakeupOption::WakeupMidKick;
        if (const FBakedMove* Move = Moveset.GetWakeupMove(Kick))
        {
            FFighterStateMachine::StartBakedMove(Fighter, *Move);
            Fighter.ActiveWakeupOption = Kick;
            Fighter.InputBuffer.ConsumeBufferedAction();
        }
        return true;
    }
    if (Buttons & 1)
    {
        BeginWakeup(Fighter, bDown ? EWakeupOption::SideRollRight : EWakeupOption::SideRollLeft,
            Axis.RightAxis * FFixed32::FromInt(bDown ? 4 : -4));
    }
    else if (Frame.NumpadDir == ENumpadDir::Up)
    {
        BeginWakeup(Fighter, EWakeupOption::QuickStand, {});
    }
    else if (Frame.NumpadDir == ENumpadDir::Back)
    {
        BeginWakeup(Fighter, EWakeupOption::BackRoll, Axis.ForwardAxis * FFixed32::FromInt(-5));
    }
    return true;
}

void FGroundStateSolver::ResolveOTGHit(FFighterSimState& Fighter, const FBakedMove& Move, const FFixedVec2& Direction)
{
    Fighter.ConsecutiveOTGHits = FMath::Min(Fighter.ConsecutiveOTGHits + 1, 8);
    const EGroundedOrientation Flipped = static_cast<EGroundedOrientation>(static_cast<uint8>(Fighter.GroundOrientation) ^ 2);
    if (Move.bGroundFlips)
    {
        FFixedVec3 Velocity{};
        Velocity.SetXY(Direction * FFixed32::FromInt(2));
        Velocity.Z = FFixed32::FromRaw(3500);
        FFighterStateMachine::EnterLaunch(Fighter, Velocity);
    }
    const int32 Slide = Fighter.ConsecutiveOTGHits >= 2 ? 18 : 6;
    Fighter.GroundOrientation = Flipped;
    Fighter.HitPushVelocity = Direction * FFixed32::FromInt(Slide);
}

bool FGroundStateSolver::CanGuardDuringWakeup(const FFighterSimState& Fighter)
{
    return Fighter.CurrentState == EFighterState::Wakeup &&
        ((Fighter.ActiveWakeupOption == EWakeupOption::QuickStand && Fighter.StateFrame >= 6) ||
         (Fighter.ActiveWakeupOption == EWakeupOption::BackRoll && Fighter.StateFrame >= 15));
}

bool FGroundStateSolver::UsesLyingHurtbox(const FFighterSimState& Fighter)
{
    if (Fighter.CurrentState == EFighterState::Grounded) { return true; }
    if (Fighter.CurrentState != EFighterState::Wakeup) { return false; }
    return Fighter.ActiveWakeupOption == EWakeupOption::BackRoll ||
        Fighter.ActiveWakeupOption == EWakeupOption::SideRollLeft || Fighter.ActiveWakeupOption == EWakeupOption::SideRollRight;
}
