#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "TestFighterMoveset.h"
#include "../Presentation/FightingMatchManager.h"
#include "../UI/CombatHUDWidget.h"
#include "EngineUtils.h"
#include "HAL/PlatformTime.h"
#include "Tests/AutomationEditorCommon.h"

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FVerifySystem14PIE, FAutomationTestBase*, Test, double, Deadline);

bool FVerifySystem14PIE::Update()
{
    UWorld* World = GEditor ? GEditor->PlayWorld : nullptr;
    if (!World || !World->HasBegunPlay())
    {
        if (FPlatformTime::Seconds() < Deadline) { return false; }
        Test->AddError(TEXT("PIE failed to start."));
        return true;
    }
    TActorIterator<AFightingMatchManager> Match(World);
    if (!Match)
    {
        Test->AddError(TEXT("Match fixture did not spawn."));
        return true;
    }
    Match->RestartMatch();
    const FMatchStateSnapshot& State = Match->GetCurrentSnapshot();
    const auto Step = [&Match](int32 Frames = 1, uint16 P1 = 0, uint16 P2 = 0)
    {
        for (int32 Index = 0; Index < Frames; ++Index)
        {
            Match->StepSimulation({{P1, P2}, true}, false);
        }
    };
    const uint16 Jab = InputBit(EInputBit::LP_1);
    Step(119, Jab | InputBit(EInputBit::Right));
    Test->TestTrue(TEXT("Intro locks movement, attacks, and timer"),
        State.MatchFlow.Phase == EMatchPhase::RoundIntro && State.MatchFlow.RoundTimerFrames == 3600 &&
        State.Fighters[0].Position.GetXY() == Match->GetBakedStage().SpawnXY[0] && State.Fighters[0].ActiveMoveID < 0);
    Step();
    Test->TestTrue(TEXT("Frame 120 starts combat at 60 seconds"),
        State.MatchFlow.Phase == EMatchPhase::ActiveCombat && FHUDViewModel::FromSnapshot(State).TimerSeconds == 60);
    FMatchStateSnapshot Active = State;
    Active.Fighters[0].Position.X = FFixed32::FromInt(-52);
    Active.Fighters[1].Position.X = FFixed32::FromInt(52);
    const auto LoadAttack = [&Match, &Active](int32 Health, int32 Move, bool bHeat)
    {
        FMatchStateSnapshot Setup = Active;
        Setup.Fighters[0].Health = Health;
        Setup.Fighters[0].ActiveMoveID = Move;
        Setup.Fighters[0].StateFrame = Match->GetBakedMoveset(0).GetMove(Move)->StartupFrames - 1;
        Setup.Fighters[0].CurrentState = EFighterState::AttackStartup;
        if (bHeat)
        {
            FMatchFlowSolver::TryActivateHeat(Setup.Fighters[0], 600);
        }
        Match->LoadState(Setup);
    };
    LoadAttack(45, 0, false);
    Step(1, 0, InputBit(EInputBit::Up));
    const auto& Hits = Match->GetResolvedHits();
    Test->TestTrue(TEXT("Rage lights at 25% and grants integer 10% damage"),
        State.Fighters[0].bCanUseRageArt && Hits.Count == 1 && Hits.Hits[0].Damage == 22 &&
        FHUDViewModel::FromSnapshot(State).FighterOne.bInRage);
    const uint32 FirstHash = ComputeSnapshotChecksum(State);
    LoadAttack(45, 0, false);
    Step(1, 0, InputBit(EInputBit::Up));
    Test->TestEqual(TEXT("Replay reproduces resource and round state"), ComputeSnapshotChecksum(State), FirstHash);
    LoadAttack(180, 0, true);
    Step();
    Test->TestTrue(TEXT("Heat adds recoverable chip without draining during an attack"),
        Hits.Count == 1 && Hits.Hits[0].Damage == 3 && State.Fighters[1].RecoverableHealth == 3 &&
        State.Fighters[0].HeatFramesRemaining == 600);
    LoadAttack(180, 3, false);
    Step(1, 0, InputBit(EInputBit::Up));
    Test->TestTrue(TEXT("Engager starts 900 frames of Heat and opens the dash window"),
        State.Fighters[0].HeatFramesRemaining == 900 && State.Fighters[0].HeatDashFrames > 0);
    Match->LoadState(Active);
    Step(1, InputBit(EInputBit::Heat));
    Step(599);
    Test->TestTrue(TEXT("Burst drains during neutral and cannot be reused"), !State.Fighters[0].bInHeat &&
        State.Fighters[0].bHeatUsedThisRound);
    Step(1, InputBit(EInputBit::Heat));
    Test->TestFalse(TEXT("Burst remains unavailable"), State.Fighters[0].bInHeat);
    auto Rage = Active;
    Rage.Fighters[0].Health = 45;
    Match->LoadState(Rage);
    Step(1, InputBit(EInputBit::Rage));
    Test->TestTrue(TEXT("Rage macro starts the designated move and consumes the round use"),
        State.Fighters[0].bUsingRageArt && State.Fighters[0].ActiveMoveID == 3 && !State.Fighters[0].bCanUseRageArt);

    auto Timeout = Active;
    Timeout.GlobalHitstopFrames = 2;
    Timeout.Fighters[0].Health = 50;
    Timeout.Fighters[0].MaxHealth = 60;
    Timeout.Fighters[1].Health = 70;
    Match->LoadState(Timeout);
    Match->SetRoundTimer(1);
    Step(2);
    Test->TestEqual(TEXT("Global hitstop pauses timer"), State.MatchFlow.RoundTimerFrames, 1);
    Step();
    Test->TestTrue(TEXT("Timeout awards the higher percentage even with less raw health"),
        State.MatchFlow.Finish == ERoundFinish::TimeOver && State.MatchFlow.RoundWins[0] == 1);
    Match->LoadState(Active);
    for (int32 Round = 1; Round <= 3; ++Round)
    {
        auto KO = State;
        KO.Fighters[1].Health = 0;
        KO.Fighters[0].RecoverableHealth = 7;
        KO.Fighters[0].bHeatUsedThisRound = true;
        Match->LoadState(KO);
        Step();
        Test->TestTrue(TEXT("KO awards a round and begins slow motion"),
            State.MatchFlow.Phase == EMatchPhase::KOSlowMo && State.MatchFlow.RoundWins[0] == Round);
        Step(90);
        Test->TestTrue(TEXT("KO lasts exactly 90 frames"), State.MatchFlow.Phase == EMatchPhase::RoundOver);
        Step(120);
        if (Round < 3)
        {
            Test->TestTrue(TEXT("Next round restores spawn, full health and resources"),
                State.MatchFlow.RoundNumber == Round + 1 && State.Fighters[1].Health == State.Fighters[1].MaxHealth &&
                State.Fighters[0].RecoverableHealth == 0 && !State.Fighters[0].bHeatUsedThisRound);
            Step(120);
        }
    }
    Test->TestTrue(TEXT("Third win ends the match"), State.MatchFlow.Phase == EMatchPhase::MatchOver);
    auto DoubleKO = Active;
    DoubleKO.MatchFlow.RoundWins[0] = DoubleKO.MatchFlow.RoundWins[1] = 2;
    DoubleKO.Fighters[0].Health = DoubleKO.Fighters[1].Health = 0;
    Match->LoadState(DoubleKO);
    Step(211);
    Test->TestTrue(TEXT("Double KO at match point starts an extra round"),
        State.MatchFlow.Phase == EMatchPhase::RoundIntro && State.MatchFlow.RoundWins[0] == 2 && State.MatchFlow.RoundWins[1] == 2);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSystem14MatchFlowTest, "BackyardBeatdown.System14.MatchFlowPIE",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSystem14MatchFlowTest::RunTest(const FString& Parameters)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    AFightingMatchManager* Match = World ? World->SpawnActor<AFightingMatchManager>() : nullptr;
    if (!TestNotNull(TEXT("Match fixture"), Match))
    {
        return false;
    }
    auto* Moves = MakeTestFighterMoveset(Match);
    Moves->Moves[0]->Damage = 20;
    Moves->Moves[3]->bIsHeatEngager = true;
    Match->FighterOneMoveset = Match->FighterTwoMoveset = Moves;
    Match->bEnableMatchFlow = true;
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FVerifySystem14PIE(this, FPlatformTime::Seconds() + 30));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
