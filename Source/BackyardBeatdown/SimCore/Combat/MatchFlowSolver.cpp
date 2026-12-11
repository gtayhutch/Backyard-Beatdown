#include "MatchFlowSolver.h"
#include "GroundStateSolver.h"
#include "../Types/SimTypes.h"

namespace
{
    void EnterPhase(FMatchFlowState& Flow, EMatchPhase Phase)
    {
        Flow.Phase = Phase;
        Flow.PhaseFrame = 0;
    }

    int32 HealthPercent(const FFighterSimState& Fighter)
    {
        return Fighter.MaxHealth > 0 ? static_cast<int32>(int64{Fighter.Health} * 1000 / Fighter.MaxHealth) : 0;
    }
}

void FMatchFlowSolver::StartRound(FMatchStateSnapshot& State, const FBakedStage& Stage)
{
    for (int32 Index = 0; Index < 2; ++Index)
    {
        FFighterSimState& Fighter = State.Fighters[Index];
        const int32 MaxHealth = Fighter.MaxHealth;
        Fighter = {};
        Fighter.Health = Fighter.MaxHealth = MaxHealth;
        Fighter.Position.SetXY(Stage.SpawnXY[Index]);
        Fighter.Position.Z = Stage.FloorZ;
    }
    State.BrokenWallMask = 0;
    State.FloorBreakCount = 0;
    State.ActiveStageZone = 0;
    State.ThrowLock = {};
    State.GlobalHitstopFrames = 0;
    FCombatAxisFrame Axes[2];
    FCombatAxisSolver::UpdateAxes(State, Axes);
    FCombatAxisSolver::UpdateCameraReference(State);
    State.MatchTimerFrames = State.MatchFlow.RoundTimerFrames = 60 * kSimTickRate;
    State.MatchFlow.Finish = ERoundFinish::None;
    State.MatchFlow.LastRoundWinner = -1;
    EnterPhase(State.MatchFlow, EMatchPhase::RoundIntro);
}

bool FMatchFlowSolver::BeginFrame(FMatchStateSnapshot& State, const FBakedStage& Stage, uint8 FrozenMask)
{
    FMatchFlowState& Flow = State.MatchFlow;
    switch (Flow.Phase)
    {
    case EMatchPhase::RoundIntro:
        if (++Flow.PhaseFrame >= 120)
        {
            EnterPhase(Flow, EMatchPhase::ActiveCombat);
        }
        return false;
    case EMatchPhase::ActiveCombat:
        ++Flow.PhaseFrame;
        if (!Flow.bTraining && FrozenMask != 3 && Flow.RoundTimerFrames > 0)
        {
            --Flow.RoundTimerFrames;
            State.MatchTimerFrames = Flow.RoundTimerFrames;
        }
        for (FFighterSimState& Fighter : State.Fighters)
        {
            UpdateRage(Fighter);
        }
        return true;
    case EMatchPhase::KOSlowMo:
        if (++Flow.PhaseFrame >= 90)
        {
            EnterPhase(Flow, EMatchPhase::RoundOver);
        }
        return false;
    case EMatchPhase::RoundOver:
        if (++Flow.PhaseFrame >= 120)
        {
            if (Flow.RoundWins[0] >= Flow.RoundsToWin || Flow.RoundWins[1] >= Flow.RoundsToWin)
            {
                EnterPhase(Flow, EMatchPhase::MatchOver);
            }
            else
            {
                ++Flow.RoundNumber;
                StartRound(State, Stage);
            }
        }
        return false;
    case EMatchPhase::MatchOver:
        return false;
    }
    return false;
}

void FMatchFlowSolver::FinishFrame(FMatchStateSnapshot& State, uint8 FrozenMask, FFixed32 FloorZ)
{
    FMatchFlowState& Flow = State.MatchFlow;
    for (int32 Index = 0; Index < 2; ++Index)
    {
        FFighterSimState& Fighter = State.Fighters[Index];
        const FFighterSimState& Opponent = State.Fighters[1 - Index];
        UpdateRage(Fighter);
        if (Flow.bTraining)
        {
            const bool bRecoverable = Fighter.Health < Fighter.MaxHealth || Fighter.bHeatUsedThisRound || Fighter.bRageArtUsedThisRound;
            Fighter.Health = FMath::Max(1, Fighter.Health);
            if (bRecoverable && FrozenMask == 0 && IsActionable(Fighter.CurrentState) && IsActionable(Opponent.CurrentState))
            {
                Fighter.TrainingRecoveryFrames = FMath::Max(0, Fighter.TrainingRecoveryFrames) + 1;
                if (Fighter.TrainingRecoveryFrames == 90)
                {
                    Fighter.Health = Fighter.MaxHealth;
                    Fighter.RecoverableHealth = 0;
                    Fighter.bHeatUsedThisRound = Fighter.bRageArtUsedThisRound = false;
                    if (Fighter.bInHeat)
                    {
                        Fighter.HeatFramesRemaining = Fighter.HeatDurationFrames;
                    }
                    Fighter.TrainingRecoveryFrames = 0;
                    UpdateRage(Fighter);
                }
            }
            else if (bRecoverable)
            {
                Fighter.TrainingRecoveryFrames = -1;
            }
        }
        if (Fighter.bInHeat && !(FrozenMask & (1u << Index)) && IsActionable(Fighter.CurrentState) &&
            Opponent.ComboState.HitCount == 0 && !IsGrounded(Opponent.CurrentState))
        {
            Fighter.bInHeat = --Fighter.HeatFramesRemaining > 0;
        }
    }
    if (Flow.bTraining)
    {
        return;
    }
    const bool bFirstKO = State.Fighters[0].Health <= 0;
    const bool bSecondKO = State.Fighters[1].Health <= 0;
    if (bFirstKO || bSecondKO)
    {
        for (FFighterSimState& Fighter : State.Fighters)
        {
            if (Fighter.Health <= 0 && !IsGrounded(Fighter.CurrentState) && !IsAirborne(Fighter.CurrentState))
            {
                FGroundStateSolver::EnterGrounded(Fighter, EGroundedOrientation::FaceUpFeetToward,
                    FloorZ, false);
            }
        }
        Flow.LastRoundWinner = bFirstKO && bSecondKO ? 2 : bFirstKO ? 1 : 0;
        if (Flow.LastRoundWinner == 2)
        {
            const int32 MatchPoint = Flow.RoundsToWin - 1;
            if (Flow.RoundWins[0] < MatchPoint || Flow.RoundWins[1] < MatchPoint)
            {
                ++Flow.RoundWins[0];
                ++Flow.RoundWins[1];
            }
            Flow.Finish = ERoundFinish::DoubleKnockout;
        }
        else
        {
            ++Flow.RoundWins[Flow.LastRoundWinner];
            const FFighterSimState& Winner = State.Fighters[Flow.LastRoundWinner];
            Flow.Finish = Winner.Health == Winner.MaxHealth ? ERoundFinish::Perfect : ERoundFinish::Knockout;
        }
        EnterPhase(Flow, EMatchPhase::KOSlowMo);
    }
    else if (Flow.RoundTimerFrames == 0 && FrozenMask != 3)
    {
        const int32 First = HealthPercent(State.Fighters[0]);
        const int32 Second = HealthPercent(State.Fighters[1]);
        Flow.LastRoundWinner = First == Second ? 2 : First > Second ? 0 : 1;
        if (Flow.LastRoundWinner != 2)
        {
            ++Flow.RoundWins[Flow.LastRoundWinner];
        }
        Flow.Finish = ERoundFinish::TimeOver;
        EnterPhase(Flow, EMatchPhase::RoundOver);
    }
}

void FMatchFlowSolver::UpdateRage(FFighterSimState& Fighter)
{
    Fighter.bInRage = Fighter.Health > 0 && int64{Fighter.Health} * 4 <= Fighter.MaxHealth;
    Fighter.bCanUseRageArt = Fighter.bInRage && !Fighter.bRageArtUsedThisRound;
}

bool FMatchFlowSolver::TryActivateHeat(FFighterSimState& Fighter, int32 Frames)
{
    if (Fighter.bHeatUsedThisRound || Fighter.bInHeat || Fighter.Health <= 0)
    {
        return false;
    }
    Fighter.bHeatUsedThisRound = Fighter.bInHeat = true;
    Fighter.HeatFramesRemaining = Frames;
    Fighter.HeatDurationFrames = Frames;
    return true;
}
