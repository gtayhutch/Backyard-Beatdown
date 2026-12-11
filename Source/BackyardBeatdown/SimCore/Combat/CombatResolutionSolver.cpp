#include "CombatResolutionSolver.h"

#include "FighterStateMachine.h"
#include "GroundStateSolver.h"
#include "../Types/SimTypes.h"
#include "Math/UnrealMathUtility.h"

namespace
{
    bool CanGuard(EFighterState State)
    {
        return State == EFighterState::Idle || State == EFighterState::WalkBackward || State == EFighterState::FullCrouch ||
            State == EFighterState::CrouchTransition || State == EFighterState::BlockstunHighMid || State == EFighterState::BlockstunLow;
    }

    bool IsCrouchGuard(const FFighterSimState& Fighter)
    {
        return Fighter.CurrentState == EFighterState::FullCrouch ||
            Fighter.InputBuffer.GetFrame().NumpadDir == ENumpadDir::DownBack;
    }

    bool Blocks(const FFighterSimState& Fighter, const FBakedMove& Attack)
    {
        if (Fighter.bIsBackturned || (!CanGuard(Fighter.CurrentState) && !FGroundStateSolver::CanGuardDuringWakeup(Fighter)))
        {
            return false;
        }
        if (IsCrouchGuard(Fighter))
        {
            return Attack.HitLevel == EHitLevel::Low || Attack.HitLevel == EHitLevel::SpecialMid;
        }
        const ENumpadDir Direction = Fighter.InputBuffer.GetFrame().NumpadDir;
        const bool bHoldingBack = Direction == ENumpadDir::Back;
        const bool bNeutralGuard = Direction == ENumpadDir::Neutral && Fighter.CurrentState == EFighterState::Idle &&
            !Attack.bBreaksNeutralGuard && !Fighter.bSuppressNeutralGuard;
        return (bHoldingBack || bNeutralGuard) &&
            (Attack.HitLevel == EHitLevel::High || Attack.HitLevel == EHitLevel::Mid || Attack.HitLevel == EHitLevel::SpecialMid);
    }

    int32 ApplyDamage(FFighterSimState& Fighter, int32 Amount, bool bGray, bool bChip)
    {
        const int32 Limit = FMath::Max(0, Fighter.Health - (bChip ? 1 : 0));
        const int32 Damage = FMath::Clamp(Amount, 0, Limit);
        Fighter.Health -= Damage;
        if (bGray && Fighter.Health > 0)
        {
            Fighter.RecoverableHealth += Damage;
        }
        Fighter.RecoverableHealth = Fighter.Health > 0 ?
            FMath::Min(Fighter.RecoverableHealth, Fighter.MaxHealth - Fighter.Health) : 0;
        return Damage;
    }

    int32 ReactionFrames(const FFighterSimState& Attacker, const FBakedMove& Move, int32 Advantage)
    {
        // Positive attacker advantage means the defender becomes actionable later.
        return static_cast<int32>(FMath::Clamp<int64>(int64{Move.TotalFrames()} - Attacker.StateFrame + Advantage, 1, MAX_int32));
    }

    FFixedVec3 LaunchInDirection(FFixedVec3 Local, const FFixedVec2& Direction)
    {
        const FFixedVec2 Right{-Direction.Y, Direction.X};
        Local.SetXY(Direction * Local.X + Right * Local.Y);
        return Local;
    }
}

bool FCombatResolutionSolver::IsArmored(const FFighterSimState& Fighter, const FBakedMove* Move)
{
    return Move && IsAttacking(Fighter.CurrentState) && Move->bIsPowerCrush &&
        Fighter.StateFrame >= Move->ArmorStartFrame && Fighter.StateFrame <= Move->ArmorEndFrame;
}

bool FCombatResolutionSolver::TryWallSplat(FMatchStateSnapshot& State, int32 FighterIndex, const FBakedStage& Stage,
    const FFixedVec2& Knockback, FFixed32 PushRadius, bool bCanBreakWall)
{
    FFighterSimState& Fighter = State.Fighters[FighterIndex];
    const FWallProximityResult Wall = FStageCollisionSolver::QueryWallProximity(Stage, Fighter.Position.GetXY(),
        Knockback, PushRadius, State.BrokenWallMask);
    if (!Wall.bNearWall || Wall.DistanceToWall > FFixed32::FromInt(45) || Wall.ImpactType != EWallImpactType::FlushWallSplat)
    {
        return false;
    }
    if (bCanBreakWall && FStageCollisionSolver::TryTriggerWallBreak(State, Stage, Wall.SegmentIndex))
    {
        return false;
    }
    const FFixed32 Distance = FStageCollisionSolver::GetSignedWallDistance(Stage.Walls[Wall.SegmentIndex], Fighter.Position.GetXY());
    Fighter.Position.SetXY(Fighter.Position.GetXY() + Wall.WallInwardNormal * (PushRadius - Distance));
    Fighter.FacingYaw = FFixedTrig::Atan2(Wall.WallInwardNormal.Y, Wall.WallInwardNormal.X);
    FFighterStateMachine::EnterHitstun(Fighter, 36);
    Fighter.CurrentState = EFighterState::WallSplat;
    Fighter.HitPushVelocity = {};
    Fighter.ComboState.bIsWallCombo = true;
    Fighter.ComboState.WallHitCount = 0;
    FStageCollisionSolver::ResolveStageBounds(State, Stage, PushRadius);
    return true;
}

FResolvedFrameHits FCombatResolutionSolver::ResolveHits(FMatchStateSnapshot& State, const FFrameHits& Contacts,
    const FBakedMoveset (&Movesets)[2], const FBakedStage& Stage, const FCombatAxisFrame (&Axes)[2], FFixed32 PushRadius)
{
    FResolvedFrameHits Results;
    if (Contacts.Count == 0)
    {
        return Results;
    }
    const FFighterSimState AtContact[2] = {State.Fighters[0], State.Fighters[1]};
    int32 Rally[2]{};
    bool bPendingHeatEngager[2] = {false, false};
    for (int32 Index = 0; Index < Contacts.Count; ++Index)
    {
        const FHitEvent& Hit = Contacts.Events[Index];
        const FFighterSimState& AttackerAtContact = AtContact[Hit.AttackerIndex];
        const FFighterSimState& DefenderAtContact = AtContact[Hit.DefenderIndex];
        FFighterSimState& Attacker = State.Fighters[Hit.AttackerIndex];
        FFighterSimState& Defender = State.Fighters[Hit.DefenderIndex];
        const FBakedMove* Move = Movesets[Hit.AttackerIndex].GetMove(Hit.MoveID);
        if (!Move || Defender.Health <= 0)
        {
            continue;
        }
        const FBakedMove* Defense = Movesets[Hit.DefenderIndex].GetMove(DefenderAtContact.ActiveMoveID);
        const FFixedVec2 Direction = Axes[Hit.AttackerIndex].ForwardAxis;
        FResolvedHitResult& Result = Results.Hits[Results.Count++];
        Result.Hit = Hit;
        if (Blocks(DefenderAtContact, *Move))
        {
            Result.Outcome = EHitOutcome::Blocked;
            Result.StunFrames = ReactionFrames(AttackerAtContact, *Move, Move->BlockAdvantage);
            Result.FrameAdvantage = Result.StunFrames - (Move->TotalFrames() - AttackerAtContact.StateFrame);
            Result.Damage = ApplyDamage(Defender, Move->ChipDamage + (AttackerAtContact.bInHeat ? 3 : 0), true, true);
            Defender.ComboState = {};
            FFighterStateMachine::EnterBlockstun(Defender, Result.StunFrames, IsCrouchGuard(DefenderAtContact));
            const FWallProximityResult Wall = FStageCollisionSolver::QueryWallProximity(Stage, Defender.Position.GetXY(),
                Direction, PushRadius, State.BrokenWallMask);
            if (Wall.bNearWall && Wall.DistanceToWall <= PushRadius + FFixed32::FromInt(3) && Wall.ImpactType != EWallImpactType::None)
            {
                Attacker.HitPushVelocity = Direction * FFixed32::FromInt(-5);
            }
            else
            {
                Defender.HitPushVelocity = Direction * FFixed32::FromInt(5);
            }
            Rally[Hit.AttackerIndex] += 2;
            continue;
        }
        const bool bArmored = IsArmored(DefenderAtContact, Defense);
        const bool bAbsorbed = bArmored && (Move->HitLevel == EHitLevel::High || Move->HitLevel == EHitLevel::Mid);
        const bool bCounter = !bAbsorbed && (DefenderAtContact.CurrentState == EFighterState::AttackStartup ||
            (bArmored && Move->HitLevel == EHitLevel::Low));
        const bool bAir = IsAirborne(Defender.CurrentState) ||
            (Defender.ActiveWakeupOption == EWakeupOption::SpringKick && Defender.SpatialMove == ESpatialMove::Jump);
        const bool bOTG = Defender.CurrentState == EFighterState::Grounded && Move->bHitsGrounded;
        const bool bOnWall = Defender.CurrentState == EFighterState::WallSplat && Defender.ComboState.bIsWallCombo;
        const bool bJuggle = bAir || bOnWall;
        FComboState& Combo = Defender.ComboState;
        if (bOnWall)
        {
            Result.ScalePercent = FComboEngine::GetWallScalePercent(++Combo.WallHitCount);
        }
        else if (bAir)
        {
            Result.ScalePercent = FComboEngine::GetScalePercent(Combo.HitCount + 1);
        }
        else if (bOTG)
        {
            Result.ScalePercent = 80;
        }
        const int64 BaseDamage = int64{Move->Damage} * (bCounter ? 120 : 100) / 100;
        const int32 RagePercent = AttackerAtContact.bUsingRageArt ? 175 : AttackerAtContact.bInRage ? 110 : 100;
        const int64 Scaled = BaseDamage * Result.ScalePercent * RagePercent / 10000;
        Result.Damage = ApplyDamage(Defender, Move->Damage > 0 ?
            static_cast<int32>(FMath::Clamp<int64>(Scaled, 1, MAX_int32)) : 0, bAbsorbed, false);
        Rally[Hit.AttackerIndex] += 4;
        Result.Outcome = bAbsorbed ? EHitOutcome::PowerCrushAbsorbed : bCounter ? EHitOutcome::CounterHit : EHitOutcome::Hit;
        if (State.MatchFlow.bEnabled && Move->bIsHeatEngager && !bAbsorbed && !AttackerAtContact.bUsingRageArt)
        {
            bPendingHeatEngager[Hit.AttackerIndex] = true;
        }
        if (bOTG)
        {
            FGroundStateSolver::ResolveOTGHit(Defender, *Move, Direction);
            const FWallProximityResult Wall = FStageCollisionSolver::QueryWallProximity(Stage, Defender.Position.GetXY(),
                Direction, PushRadius, State.BrokenWallMask);
            if (Defender.ConsecutiveOTGHits >= 2 && Wall.bNearWall && Wall.ImpactType != EWallImpactType::None)
            {
                Attacker.HitPushVelocity = -Defender.HitPushVelocity;
                Defender.HitPushVelocity = {};
            }
            continue;
        }
        if (bAbsorbed && Defender.Health > 0)
        {
            continue;
        }
        const bool bLaunch = bCounter ? Move->bLaunchesOnCH || Move->bLaunchesOnHit : Move->bLaunchesOnHit;
        if (bJuggle || bLaunch)
        {
            Combo.HitCount = FMath::Min(Combo.HitCount + 1, 1024);
            Combo.TotalComboDamage = FMath::Min(Combo.TotalComboDamage + Result.Damage, Defender.MaxHealth);
        }
        if (bOnWall)
        {
            if (Combo.WallHitCount >= 3)
            {
                Defender.StunRemainingFrames = 0;
                FComboEngine::FinishMovement(Defender, Stage.FloorZ);
                FGroundStateSolver::OnLanded(Defender, Axes[Hit.DefenderIndex], Stage.FloorZ);
            }
            continue;
        }
        if (Move->bIsWallSplat && TryWallSplat(State, Hit.DefenderIndex, Stage, Direction, PushRadius, Move->bBreaksWalls))
        {
            Result.bWallSplat = true;
            Result.StunFrames = 36;
            Result.FrameAdvantage = Result.StunFrames - (Move->TotalFrames() - AttackerAtContact.StateFrame);
            continue;
        }
        if (bAir)
        {
            Result.bTornado = Move->bIsTornado && !Combo.bUsedTornado;
            FComboEngine::Refloat(Defender, Direction, Result.bTornado);
        }
        else if (bLaunch)
        {
            const FFixedVec3 Local = bCounter && Move->bLaunchesOnCH ? Move->CHLaunchVelocity : Move->LaunchVelocity;
            FFighterStateMachine::EnterLaunch(Defender, LaunchInDirection(Local, Direction));
        }
        else if (bCounter && Move->bKnocksDownOnCH)
        {
            FGroundStateSolver::EnterGrounded(Defender, EGroundedOrientation::FaceUpFeetToward, Stage.FloorZ, false);
        }
        else
        {
            Result.StunFrames = ReactionFrames(AttackerAtContact, *Move, bCounter ? Move->CounterHitAdvantage : Move->HitAdvantage);
            Result.FrameAdvantage = Result.StunFrames - (Move->TotalFrames() - AttackerAtContact.StateFrame);
            FFighterStateMachine::EnterHitstun(Defender, Result.StunFrames, bCounter);
            Defender.HitPushVelocity = Direction * FFixed32::FromInt(5);
        }
    }
    for (int32 Index = 0; Index < 2; ++Index)
    {
        if (bPendingHeatEngager[Index] && State.Fighters[Index].Health > 0 &&
            FMatchFlowSolver::TryActivateHeat(State.Fighters[Index], FMatchFlowSolver::HeatEngagerFrames))
        {
            State.Fighters[Index].HeatDashFrames = 90;
        }
    }
    for (int32 FighterIndex = 0; FighterIndex < 2; ++FighterIndex)
    {
        FFighterSimState& Fighter = State.Fighters[FighterIndex];
        const int32 Restored = Fighter.Health > 0 ? FMath::Min(Rally[FighterIndex], Fighter.RecoverableHealth) : 0;
        Fighter.Health += Restored;
        Fighter.RecoverableHealth -= Restored;
    }
    return Results;
}
