#include "CombatPresentationBus.h"

#include "FighterFeedbackComponent.h"
#include "FightingMatchManager.h"

void FCombatPresentationBus::RecordFrame(const AFightingMatchManager& Match, const FMatchStateSnapshot& Previous, bool bIsResimulating)
{
    const FMatchStateSnapshot& State = Match.GetCurrentSnapshot();
    if (bIsResimulating || State.SimFrame == Previous.SimFrame)
    {
        return;
    }
    const FResolvedFrameHits& Resolved = Match.GetResolvedHits();
    for (int32 Index = 0; Index < Resolved.Count; ++Index)
    {
        const FResolvedHitResult& Contact = Resolved.Hits[Index];
        const FHitEvent& Hit = Contact.Hit;
        const FBakedMove* Move = Match.GetBakedMoveset(Hit.AttackerIndex).GetMove(Hit.MoveID);
        EHitPresentationType Type = EHitPresentationType::NormalHit;
        switch (Contact.Outcome)
        {
        case EHitOutcome::Blocked: Type = EHitPresentationType::Blocked; break;
        case EHitOutcome::CounterHit: Type = EHitPresentationType::CounterHit; break;
        case EHitOutcome::PowerCrushAbsorbed: Type = EHitPresentationType::PowerCrushAbsorb; break;
        default: break;
        }
        FHitPresentationEvent Event;
        Event.SimFrame = State.SimFrame;
        Event.AttackerIndex = Hit.AttackerIndex;
        Event.DefenderIndex = Hit.DefenderIndex;
        Event.Type = Type;
        Event.WorldLocation = Hit.ContactPoint.ToFVector();
        Event.Damage = Contact.Damage;
        Event.HitLevel = Move ? Move->HitLevel : EHitLevel::Mid;
        Pending.Add(Event);
        if (Contact.bTornado)
        {
            Event.Type = EHitPresentationType::Tornado;
            Pending.Add(Event);
        }
        if (Contact.bWallSplat)
        {
            Event.Type = EHitPresentationType::WallSplat;
            Pending.Add(Event);
        }
    }
    const auto Add = [this, &State](EHitPresentationType Type, int32 Attacker, const FVector& Position)
    {
        FHitPresentationEvent Event;
        Event.SimFrame = State.SimFrame;
        Event.AttackerIndex = Attacker;
        Event.DefenderIndex = 1 - Attacker;
        Event.Type = Type;
        Event.WorldLocation = Position;
        Pending.Add(Event);
    };
    if (State.ThrowLock.bActive && !Previous.ThrowLock.bActive)
    {
        const int32 Attacker = State.ThrowLock.AttackerIndex;
        Add(EHitPresentationType::ThrowConnect, Attacker, State.Fighters[1 - Attacker].Position.ToFVector());
    }
    else if (Previous.ThrowLock.bActive && !State.ThrowLock.bActive)
    {
        const int32 Attacker = Previous.ThrowLock.AttackerIndex;
        if (State.Fighters[Attacker].CurrentState == EFighterState::ThrowBreak)
        {
            Add(EHitPresentationType::ThrowBreak, Attacker, State.Fighters[1 - Attacker].Position.ToFVector());
        }
    }
    const FBakedStage& Stage = Match.GetBakedStage();
    const uint16 NewlyBroken = State.BrokenWallMask & ~Previous.BrokenWallMask;
    for (int32 Index = 0; Index < Stage.WallCount && NewlyBroken != 0; ++Index)
    {
        if (NewlyBroken & (1u << Index))
        {
            const FFixedVec2 Mid = (Stage.Walls[Index].Start + Stage.Walls[Index].End) * FFixed32::FromRaw(500);
            const int32 Attacker = Resolved.Count > 0 ? Resolved.Hits[0].Hit.AttackerIndex : 0;
            Add(EHitPresentationType::WallBreak, Attacker, FVector(Mid.X.ToFloat(), Mid.Y.ToFloat(), Stage.FloorZ.ToFloat() + 100.0f));
        }
    }
    for (int32 Index = 0; Index < 2; ++Index)
    {
        const FFighterSimState& Before = Previous.Fighters[Index];
        const FFighterSimState& Fighter = State.Fighters[Index];
        if (Before.Health > 0 && Fighter.Health <= 0)
        {
            Add(EHitPresentationType::RoundKO, 1 - Index, Fighter.Position.ToFVector());
        }
        if (Before.CurrentState != EFighterState::WallSplat && Fighter.CurrentState == EFighterState::WallSplat)
        {
            bool bContactSplat = false;
            for (int32 Contact = 0; Contact < Resolved.Count; ++Contact)
            {
                bContactSplat |= Resolved.Hits[Contact].bWallSplat && Resolved.Hits[Contact].Hit.DefenderIndex == Index;
            }
            if (!bContactSplat)
            {
                Add(EHitPresentationType::WallSplat, 1 - Index, Fighter.Position.ToFVector());
            }
        }
        const FBakedMove* Move = Match.GetBakedMoveset(Index).GetMove(Fighter.ActiveMoveID);
        if (Fighter.StateFrame == 0 && (Before.ActiveMoveID != Fighter.ActiveMoveID || Before.StateFrame != 0) &&
            Move && Move->TrackingType == ETrackingType::Homing)
        {
            Add(EHitPresentationType::HomingTrail, Index, Fighter.Position.ToFVector());
        }
        if (Before.CurrentState == EFighterState::AttackActive && Before.LandedHitIDMask == 0 &&
            (Fighter.CurrentState == EFighterState::AttackRecovery || Fighter.CurrentState == EFighterState::Idle))
        {
            Add(EHitPresentationType::WhiffSwing, Index, Fighter.Position.ToFVector());
        }
    }
}

void FCombatPresentationBus::Flush(UFighterFeedbackComponent& Feedback)
{
    if (Pending.IsEmpty())
    {
        return;
    }
    TArray<FHitPresentationEvent, TInlineAllocator<64>> Events = MoveTemp(Pending);
    Pending.Reset();
    for (const FHitPresentationEvent& Event : Events)
    {
        Feedback.Dispatch(Event);
    }
}

void FCombatPresentationBus::Append(FCombatPresentationBus& Source)
{
    Pending.Append(Source.Pending);
    Source.Reset();
}
