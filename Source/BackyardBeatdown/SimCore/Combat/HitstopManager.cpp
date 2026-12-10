#include "HitstopManager.h"

#include "../Types/SimTypes.h"

uint8 FHitstopManager::Advance(FMatchStateSnapshot& State)
{
    const bool bGlobal = State.GlobalHitstopFrames > 0;
    State.GlobalHitstopFrames -= bGlobal;
    uint8 Frozen = 0;
    for (int32 Index = 0; Index < 2; ++Index)
    {
        FFighterSimState& Fighter = State.Fighters[Index];
        const bool bPersonal = Fighter.HitstopFrames > 0;
        Fighter.HitstopFrames -= bPersonal;
        if (bGlobal || bPersonal)
        {
            Frozen |= static_cast<uint8>(1u << Index);
        }
    }
    return Frozen;
}

void FHitstopManager::Apply(FMatchStateSnapshot& State, const FResolvedFrameHits& Hits, const FBakedMoveset (&Movesets)[2])
{
    for (int32 Index = 0; Index < Hits.Count; ++Index)
    {
        const FResolvedHitResult& Result = Hits.Hits[Index];
        const FHitEvent& Hit = Result.Hit;
        const FBakedMove* Move = Movesets[Hit.AttackerIndex].GetMove(Hit.MoveID);
        if (!Move || Move->HitstopFrames <= 0)
        {
            continue;
        }
        FFighterSimState& Attacker = State.Fighters[Hit.AttackerIndex];
        FFighterSimState& Defender = State.Fighters[Hit.DefenderIndex];
        const bool bCounter = Result.Outcome == EHitOutcome::CounterHit;
        const int32 Frames = (bCounter || Result.bWallSplat) && Move->HitstopFrames < 16 ? 16 : Move->HitstopFrames;
        Attacker.HitstopFrames = Attacker.HitstopFrames < Frames ? Frames : Attacker.HitstopFrames;
        Defender.HitstopFrames = Defender.HitstopFrames < Frames ? Frames : Defender.HitstopFrames;
        if (Defender.Health == 0 || (bCounter && Defender.CurrentState == EFighterState::AirborneLaunch))
        {
            State.GlobalHitstopFrames = State.GlobalHitstopFrames < Frames ? Frames : State.GlobalHitstopFrames;
        }
    }
}
