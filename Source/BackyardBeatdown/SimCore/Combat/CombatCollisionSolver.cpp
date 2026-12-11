#include "CombatCollisionSolver.h"
#include "GroundStateSolver.h"

#include "../Types/SimTypes.h"

namespace
{
    constexpr FFixedVec3 Point(int32 X, int32 Y, int32 Z)
    {
        return {FFixed32::FromInt(X), FFixed32::FromInt(Y), FFixed32::FromInt(Z)};
    }

    bool InCrushWindow(const FFighterSimState& Defender, const FBakedMove* Move, ECrushProperty Property)
    {
        return Move && IsAttacking(Defender.CurrentState) && Move->CrushProperty == Property &&
            Defender.StateFrame >= Move->CrushStartFrame && Defender.StateFrame <= Move->CrushEndFrame;
    }

    bool IsVulnerable(const FFighterSimState& Defender, const FBakedMove* Defense, const FBakedMove& Attack)
    {
        if (Defender.bIsInvulnerableToStrikes || (IsGrounded(Defender.CurrentState) && !Attack.bHitsGrounded) ||
            Defender.CurrentState == EFighterState::ThrowLocked)
        {
            return false;
        }
        if (Attack.HitLevel == EHitLevel::High)
        {
            return Defender.CurrentState != EFighterState::FullCrouch && Defender.CurrentState != EFighterState::BlockstunLow &&
                !InCrushWindow(Defender, Defense, ECrushProperty::HighCrush);
        }
        if (Attack.HitLevel == EHitLevel::Low)
        {
            return !IsAirborne(Defender.CurrentState) &&
                !(Defender.ActiveWakeupOption == EWakeupOption::SpringKick && Defender.SpatialMove == ESpatialMove::Jump) &&
                !InCrushWindow(Defender, Defense, ECrushProperty::LowCrush);
        }
        return true;
    }
}

FSimCapsule FCombatCollisionSolver::ToWorld(const FSimCapsule& Capsule, const FFighterSimState& Fighter)
{
    const auto Transform = [&Fighter](const FFixedVec3& Local)
    {
        const FFixedVec2 XY = Local.GetXY().RotateByDegrees(Fighter.FacingYaw) + Fighter.Position.GetXY();
        return FFixedVec3{XY.X, XY.Y, Fighter.Position.Z + Local.Z};
    };
    return {Transform(Capsule.Start), Transform(Capsule.End), Capsule.Radius};
}

FHurtboxProfile FCombatCollisionSolver::GetHurtboxes(const FFighterSimState& Fighter)
{
    FSimCapsule Local{Point(0, 0, 15), Point(0, 0, 170), FFixed32::FromInt(28)};
    if (FGroundStateSolver::UsesLyingHurtbox(Fighter))
    {
        const bool bBackRoll = Fighter.ActiveWakeupOption == EWakeupOption::BackRoll;
        Local = bBackRoll ? FSimCapsule{Point(-47, 0, 72), Point(47, 0, 72), FFixed32::FromInt(28)} :
            FSimCapsule{Point(-70, 0, 18), Point(70, 0, 18), FFixed32::FromInt(20)};
    }
    else if (IsAirborne(Fighter.CurrentState))
    {
        Local = {Point(0, 0, 80), Point(0, 0, 130), FFixed32::FromInt(32)};
    }
    else if (Fighter.CurrentState == EFighterState::FullCrouch || Fighter.CurrentState == EFighterState::BlockstunLow)
    {
        Local = {Point(0, 0, 10), Point(0, 0, 105), FFixed32::FromInt(30)};
    }
    FHurtboxProfile Profile;
    Profile.Count = 1;
    Profile.Capsules[0] = ToWorld(Local, Fighter);
    return Profile;
}

void FCombatCollisionSolver::ApplyAttackTracking(FMatchStateSnapshot& State, const FBakedMoveset (&Movesets)[2],
    const FCombatAxisFrame (&Axes)[2], uint8 FrozenMask)
{
    for (int32 Index = 0; Index < 2; ++Index)
    {
        FFighterSimState& Attacker = State.Fighters[Index];
        const FBakedMove* Move = Movesets[Index].GetMove(Attacker.ActiveMoveID);
        if ((FrozenMask & (1u << Index)) != 0 || !Move ||
            (Attacker.CurrentState != EFighterState::AttackStartup && Attacker.CurrentState != EFighterState::AttackActive))
        {
            continue;
        }
        const EFighterState Opponent = State.Fighters[1 - Index].CurrentState;
        const bool bTrackLeft = Move->TrackingType == ETrackingType::TracksLeft &&
            (Opponent == EFighterState::SidestepLeft || Opponent == EFighterState::SidewalkLeft);
        const bool bTrackRight = Move->TrackingType == ETrackingType::TracksRight &&
            (Opponent == EFighterState::SidestepRight || Opponent == EFighterState::SidewalkRight);
        const int32 EarlyTracking = Move->StartupFrames / 3;
        if (Move->TrackingType == ETrackingType::Homing || bTrackLeft || bTrackRight ||
            Attacker.StateFrame <= (EarlyTracking < 4 ? EarlyTracking : 4))
        {
            Attacker.FacingYaw = Axes[Index].AngleToOpponentDeg;
        }
    }
}

FFrameHits FCombatCollisionSolver::EvaluateCombatHits(FMatchStateSnapshot& State, const FBakedMoveset (&Movesets)[2], uint8 FrozenMask)
{
    FFrameHits PerFighter[2];
    for (int32 Index = 0; Index < 2; ++Index)
    {
        const FFighterSimState& Attacker = State.Fighters[Index];
        const FFighterSimState& Defender = State.Fighters[1 - Index];
        const FBakedMove* Attack = Movesets[Index].GetMove(Attacker.ActiveMoveID);
        const FBakedMove* Defense = Movesets[1 - Index].GetMove(Defender.ActiveMoveID);
        if ((FrozenMask & (1u << Index)) != 0 || !Attack || Attacker.CurrentState != EFighterState::AttackActive ||
            !IsVulnerable(Defender, Defense, *Attack))
        {
            continue;
        }
        uint32 FoundIDs = Attacker.LandedHitIDMask;
        const FHurtboxProfile Hurtboxes = GetHurtboxes(Defender);
        for (const FHitboxDef& Hitbox : Attack->Hitboxes)
        {
            if (PerFighter[Index].Count == FFrameHits::Capacity)
            {
                break;
            }
            if (Hitbox.HitID >= 32)
            {
                continue;
            }
            const uint32 HitBit = 1u << Hitbox.HitID;
            if ((FoundIDs & HitBit) != 0 || Attacker.StateFrame < Hitbox.ActiveStartFrame || Attacker.StateFrame > Hitbox.ActiveEndFrame)
            {
                continue;
            }
            const FSimCapsule Capsule = ToWorld(Hitbox.LocalCapsule, Attacker);
            for (int32 Hurt = 0; Hurt < Hurtboxes.Count; ++Hurt)
            {
                FFixedVec3 Contact;
                if (IntersectCapsuleCapsule(Capsule, Hurtboxes.Capsules[Hurt], Contact))
                {
                    PerFighter[Index].Events[PerFighter[Index].Count++] = {Index, 1 - Index, Attack->MoveID, Hitbox.HitID, false, Contact};
                    FoundIDs |= HitBit;
                    break;
                }
            }
        }
    }

    FFrameHits Hits;
    const bool bTrade = PerFighter[0].Count > 0 && PerFighter[1].Count > 0;
    for (int32 Sample = 0; Sample < FFrameHits::Capacity && Hits.Count < FFrameHits::Capacity; ++Sample)
    {
        for (int32 Index = 0; Index < 2 && Hits.Count < FFrameHits::Capacity; ++Index)
        {
            if (Sample < PerFighter[Index].Count)
            {
                FHitEvent Event = PerFighter[Index].Events[Sample];
                Event.bIsSimultaneousTrade = bTrade;
                Hits.Events[Hits.Count++] = Event;
                if (Event.HitID < 32)
                {
                    State.Fighters[Index].LandedHitIDMask |= 1u << Event.HitID;
                }
            }
        }
    }
    return Hits;
}
