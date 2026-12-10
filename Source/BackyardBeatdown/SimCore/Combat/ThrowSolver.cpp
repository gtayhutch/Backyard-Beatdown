#include "ThrowSolver.h"

#include "FighterStateMachine.h"
#include "MoveRouter.h"
#include "GroundStateSolver.h"
#include "../Types/SimTypes.h"
#include "Math/UnrealMathUtility.h"

namespace
{
    void ResetFighter(FFighterSimState& Fighter, EFighterState State, int32 Stun = 0)
    {
        FFighterStateMachine::EnterHitstun(Fighter, Stun);
        Fighter.CurrentState = State;
        Fighter.StunRemainingFrames = Stun;
        Fighter.ActiveThrowID = -1;
        Fighter.HitPushVelocity = {};
        Fighter.ComboState = {};
    }

    bool CanBeThrown(const FFighterSimState& Defender)
    {
        return Defender.Health > 0 && !Defender.bIsInvulnerableToThrows &&
            !(Defender.ActiveWakeupOption == EWakeupOption::SpringKick && Defender.SpatialMove == ESpatialMove::Jump) &&
            !IsAirborne(Defender.CurrentState) && !IsGrounded(Defender.CurrentState) &&
            Defender.CurrentState != EFighterState::ThrowLocked && Defender.CurrentState != EFighterState::ThrowBreak;
    }

    bool IsCrouching(const FFighterSimState& Fighter, const FBakedMove* Move)
    {
        return Fighter.CurrentState == EFighterState::FullCrouch || Fighter.CurrentState == EFighterState::BlockstunLow ||
            (Move && IsAttacking(Fighter.CurrentState) && Move->CrushProperty == ECrushProperty::HighCrush &&
                Fighter.StateFrame >= Move->CrushStartFrame && Fighter.StateFrame <= Move->CrushEndFrame);
    }

    bool SyncPair(FMatchStateSnapshot& State, int32 AttackerIndex, const FBakedStage& Stage,
        const FFixedVec2& Forward, FFixed32 PushRadius)
    {
        FFighterSimState& Attacker = State.Fighters[AttackerIndex];
        FFighterSimState& Defender = State.Fighters[1 - AttackerIndex];
        FFixedVec2 A = Attacker.Position.GetXY();
        FFixedVec2 B = A + Forward * FFixed32::FromInt(85);
        if (!Stage.bIsInfiniteStage)
        {
            for (int32 Pass = 0; Pass < 8; ++Pass)
            {
                bool bAdjusted = false;
                for (int32 Index = 0; Index < Stage.WallCount; ++Index)
                {
                    if (State.BrokenWallMask & (1u << Index))
                    {
                        continue;
                    }
                    const FBakedWallSegment& Wall = Stage.Walls[Index];
                    const FFixed32 Limit = FFixed32::Min(FStageCollisionSolver::GetSignedWallDistance(Wall, A),
                        FStageCollisionSolver::GetSignedWallDistance(Wall, B));
                    if (Limit < PushRadius)
                    {
                        const FFixedVec2 Shift = Wall.InwardNormal * ((PushRadius - Limit + FFixed32::FromRaw(4)) /
                            Wall.InwardNormal.Dot(Wall.InwardNormal));
                        A = A + Shift;
                        B = B + Shift;
                        bAdjusted = true;
                    }
                }
                if (!bAdjusted)
                {
                    break;
                }
            }
            if (!FStageCollisionSolver::ContainsCylinder(Stage, A, PushRadius, State.BrokenWallMask) ||
                !FStageCollisionSolver::ContainsCylinder(Stage, B, PushRadius, State.BrokenWallMask))
            {
                return false;
            }
        }
        Attacker.Position.SetXY(A);
        Defender.Position.SetXY(B);
        Attacker.Position.Z = Defender.Position.Z = Stage.FloorZ;
        Attacker.FacingYaw = FFixedTrig::Atan2(Forward.Y, Forward.X);
        Defender.FacingYaw = FFixedTrig::NormalizeAngle180(Attacker.FacingYaw + FFixed32::FromInt(180));
        return true;
    }

    EThrowBreakButton GetBreakRule(const FBakedThrow& Throw, const FFighterSimState& Defender, const FCombatAxisFrame& DefenderAxis)
    {
        if (Throw.Category == EThrowCategory::BackThrow) { return EThrowBreakButton::Unbreakable; }
        if (Throw.Category == EThrowCategory::SideThrowLeft) { return EThrowBreakButton::LP_1; }
        if (Throw.Category == EThrowCategory::SideThrowRight) { return EThrowBreakButton::RP_2; }
        if (Throw.Category == EThrowCategory::CrouchThrow) { return Throw.BreakButton; }
        const FFixed32 Angle = FFixedTrig::NormalizeAngle180(Defender.FacingYaw - DefenderAxis.AngleToOpponentDeg);
        if (FFixed32::Abs(Angle) > FFixed32::FromInt(135)) { return EThrowBreakButton::Unbreakable; }
        if (Angle >= FFixed32::FromInt(60)) { return EThrowBreakButton::LP_1; }
        if (Angle <= FFixed32::FromInt(-60)) { return EThrowBreakButton::RP_2; }
        return Throw.BreakButton;
    }

    bool TryBreak(FThrowLockState& Lock, const FSimInputFrame& Input, int32 SimFrame, bool bFreezeProgress)
    {
        if (Lock.bBreakFailed || Lock.EffectiveBreak == EThrowBreakButton::Unbreakable ||
            Lock.LockFrame == 0 || Lock.LockFrame > Lock.EffectiveBreakWindow)
        {
            return false;
        }
        if (!Lock.bBreakAttempted)
        {
            if (Input.NewlyPressedButtons == 0)
            {
                return false;
            }
            Lock.bBreakAttempted = true;
            Lock.FirstAttemptFrame = SimFrame;
        }
        if ((Lock.AttemptButtons & Input.ReleasedButtons) != 0)
        {
            Lock.bBreakFailed = true;
            return false;
        }
        Lock.AttemptButtons |= Input.NewlyPressedButtons;
        const uint8 Attempt = Lock.AttemptButtons;
        if (Lock.EffectiveBreak == EThrowBreakButton::Both_12)
        {
            if (SimFrame - Lock.FirstAttemptFrame <= 3 && Attempt == 3)
            {
                return true;
            }
            const bool bExpired = SimFrame - Lock.FirstAttemptFrame >= 3 ||
                (!bFreezeProgress && Lock.LockFrame == Lock.EffectiveBreakWindow);
            Lock.bBreakFailed = bExpired || Attempt == 0 || (Attempt & ~3u) != 0;
            return false;
        }
        const bool bCorrect = (Attempt == 1 && Lock.EffectiveBreak != EThrowBreakButton::RP_2) ||
            (Attempt == 2 && Lock.EffectiveBreak != EThrowBreakButton::LP_1);
        Lock.bBreakFailed = !bCorrect;
        return bCorrect;
    }
}

bool FThrowSolver::TryStart(FMatchStateSnapshot& State, int32 FighterIndex, const FBakedMoveset& Moveset,
    const FCombatAxisFrame& Axis)
{
    FFighterSimState& Fighter = State.Fighters[FighterIndex];
    const FBufferedAction& Action = Fighter.InputBuffer.PendingAction;
    if (State.ThrowLock.bActive || Fighter.Health <= 0 || !IsActionable(Fighter.CurrentState) || Action.RemainingBufferFrames <= 0)
    {
        return false;
    }
    const FBakedThrow* Chosen = nullptr;
    for (int32 ID = 0; ID < Moveset.NumThrows(); ++ID)
    {
        const FBakedThrow& Throw = *Moveset.GetThrow(ID);
        if (Throw.RequiredButtonMask != Action.Buttons ||
            (Throw.RequiredDirection != 0 && Throw.RequiredDirection != static_cast<uint8>(Action.Direction)) ||
            (Throw.RequiredMotion != EMotionType::None && (Action.MotionMask & MotionBit(Throw.RequiredMotion)) == 0) ||
            (Throw.RequiredMotion == EMotionType::JustFrame && (Action.JustFrameButtons & Throw.RequiredButtonMask) != Throw.RequiredButtonMask))
        {
            continue;
        }
        if (!Chosen || (Chosen->RequiredDirection == 0 && Throw.RequiredDirection != 0))
        {
            Chosen = &Throw;
        }
    }
    if (!Chosen)
    {
        return false;
    }
    const FBakedMove* Alternative = Moveset.GetMove(FMoveRouter::ResolveMove(Moveset, {}, Fighter.InputBuffer).MoveID);
    if (Axis.HorizontalDistance > Chosen->ThrowRange && Alternative &&
        Alternative->RequiredButtonMask == Chosen->RequiredButtonMask && Alternative->RequiredDirection == Chosen->RequiredDirection)
    {
        // The test command throw shares forward 1+2 with a longer-range strike.
        return false;
    }
    ResetFighter(Fighter, EFighterState::ThrowStartup);
    Fighter.ActiveThrowID = Chosen->ThrowID;
    Fighter.InputBuffer.ConsumeBufferedAction();
    return true;
}

void FThrowSolver::Tick(FMatchStateSnapshot& State, const FBakedMoveset (&Movesets)[2], const FBakedStage& Stage,
    const FCombatAxisFrame (&Axes)[2], FFixed32 PushRadius, bool bFreezeProgress)
{
    FThrowLockState& Lock = State.ThrowLock;
    if (Lock.bActive)
    {
        FFighterSimState& Attacker = State.Fighters[Lock.AttackerIndex];
        FFighterSimState& Defender = State.Fighters[1 - Lock.AttackerIndex];
        const FBakedThrow& Throw = *Movesets[Lock.AttackerIndex].GetThrow(Lock.ThrowID);
        Lock.LockFrame += !bFreezeProgress;
        if (TryBreak(Lock, Defender.InputBuffer.GetFrame(), State.SimFrame, bFreezeProgress))
        {
            const FFixedVec2 Separation = Axes[Lock.AttackerIndex].ForwardAxis * FFixed32::FromInt(6);
            ResetFighter(Attacker, EFighterState::ThrowBreak, 22);
            ResetFighter(Defender, EFighterState::ThrowBreak, 22 + Throw.BreakAttackerAdvantage);
            Attacker.HitPushVelocity = -Separation;
            Defender.HitPushVelocity = Separation;
            Lock = {};
        }
        else if (!bFreezeProgress && Lock.LockFrame >= Throw.TotalLockFrames)
        {
            const int32 DefenderIndex = 1 - Lock.AttackerIndex;
            Defender.Health = FMath::Max(0, Defender.Health - Throw.Damage);
            Defender.RecoverableHealth = Defender.Health > 0 ?
                FMath::Min(Defender.RecoverableHealth, Defender.MaxHealth - Defender.Health) : 0;
            if (Throw.bSideSwitchOnComplete)
            {
                Swap(Attacker.Position, Defender.Position);
                Swap(Attacker.FacingYaw, Defender.FacingYaw);
            }
            ResetFighter(Attacker, EFighterState::Idle);
            FGroundStateSolver::EnterGrounded(Defender, static_cast<EGroundedOrientation>(Throw.EndKnockdownOrientation), Stage.FloorZ, false);
            const FFixedVec2 Knockback = Throw.bSideSwitchOnComplete ? -Axes[Lock.AttackerIndex].ForwardAxis : Axes[Lock.AttackerIndex].ForwardAxis;
            if (Throw.bTriggersWallSplat)
            {
                FCombatResolutionSolver::TryWallSplat(State, DefenderIndex, Stage, Knockback, PushRadius, false);
            }
            Lock = {};
        }
        return;
    }

    if (bFreezeProgress)
    {
        return;
    }
    for (int32 Index = 0; Index < 2; ++Index)
    {
        FFighterSimState& Attacker = State.Fighters[Index];
        FFighterSimState& Defender = State.Fighters[1 - Index];
        const FBakedThrow* Throw = Movesets[Index].GetThrow(Attacker.ActiveThrowID);
        if (Attacker.CurrentState != EFighterState::ThrowStartup || !Throw)
        {
            continue;
        }
        const int32 ActiveEnd = Throw->StartupFrames + Throw->ActiveFrames;
        if (Attacker.StateFrame >= ActiveEnd + Throw->WhiffRecoveryFrames)
        {
            ResetFighter(Attacker, EFighterState::Idle);
            continue;
        }
        const FCombatAxisFrame& Axis = Axes[Index];
        const FFixed32 Angle = FFixed32::Abs(FFixedTrig::NormalizeAngle180(Attacker.FacingYaw - Axis.AngleToOpponentDeg));
        const FBakedMove* Defense = Movesets[1 - Index].GetMove(Defender.ActiveMoveID);
        if (Attacker.StateFrame < Throw->StartupFrames || Attacker.StateFrame >= ActiveEnd ||
            Axis.HorizontalDistance > Throw->ThrowRange || Angle > Throw->MaxAngleToleranceDeg ||
            !CanBeThrown(Defender) || IsCrouching(Defender, Defense) != (Throw->Category == EThrowCategory::CrouchThrow))
        {
            continue;
        }
        const bool bCounterThrow = Defender.CurrentState == EFighterState::AttackStartup || FCombatResolutionSolver::IsArmored(Defender, Defense);
        const EThrowBreakButton Rule = GetBreakRule(*Throw, Defender, Axes[1 - Index]);
        if (!SyncPair(State, Index, Stage, Axis.ForwardAxis, PushRadius))
        {
            continue;
        }
        ResetFighter(Attacker, EFighterState::ThrowLocked);
        ResetFighter(Defender, EFighterState::ThrowLocked);
        Lock.AttackerIndex = Index;
        Lock.ThrowID = Throw->ThrowID;
        Lock.bActive = true;
        Lock.EffectiveBreak = Rule;
        Lock.EffectiveBreakWindow = bCounterThrow ? FMath::Min(14, Throw->BreakWindowFrames) : Throw->BreakWindowFrames;
        break;
    }
}
