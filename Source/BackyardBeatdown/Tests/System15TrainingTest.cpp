#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "TestFighterMoveset.h"
#include "../Data/StageDataAsset.h"
#include "../Presentation/FightingMatchManager.h"
#include "../Presentation/SimDebugRenderer.h"
#include "../SimCore/Combat/GroundStateSolver.h"
#include "../UI/TrainingModeManager.h"
#include "../UI/TrainingOverlayWidget.h"
#include "EngineUtils.h"
#include "HAL/PlatformTime.h"
#include "Tests/AutomationEditorCommon.h"

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FVerifySystem15PIE, FAutomationTestBase*, Test, double, Deadline);

bool FVerifySystem15PIE::Update()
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
        Test->AddError(TEXT("Training fixture did not spawn."));
        return true;
    }
    UTrainingModeManager& Lab = *Match->GetTrainingMode();
    const FMatchStateSnapshot& State = Match->GetCurrentSnapshot();
    const FFixed32 Radius = Match->GetMovementConfig().PushRadius;
    const auto Step = [&Match](uint16 Raw = 0, int32 Count = 1)
    {
        for (int32 Index = 0; Index < Count; ++Index) { Match->StepLocalFrame({{Raw, 0}, true}); }
    };
    Lab.ResetPositions(0);
    Step(0, 10);
    Test->TestTrue(TEXT("Training starts immediately and holds its timer"),
        State.MatchFlow.Phase == EMatchPhase::ActiveCombat && State.MatchFlow.RoundTimerFrames == 3600);
    for (const int32 Side : {-1, 1})
    {
        Lab.ResetPositions(Side);
        const FFixedVec2 Offset = State.Fighters[1].Position.GetXY() - State.Fighters[0].Position.GetXY();
        Test->TestTrue(TEXT("Wall reset places the dummy against the selected wall at 140 cm"),
            Offset.Length() == FFixed32::FromInt(140) &&
            State.Fighters[1].Position.X == FFixed32::FromInt(300 * Side) - Radius * FFixed32::FromInt(Side));
    }
    Lab.ResetPositions(0);
    FMatchStateSnapshot Start = State;
    Start.Fighters[0].Position.X = FFixed32::FromInt(-52);
    Start.Fighters[1].Position.X = FFixed32::FromInt(52);
    const auto SeedHit = [&Match, &Start](int32 MoveID)
    {
        auto Setup = Start;
        Setup.Fighters[0].ActiveMoveID = MoveID;
        Setup.Fighters[0].StateFrame = Match->GetBakedMoveset(0).GetMove(MoveID)->StartupFrames - 1;
        Setup.Fighters[0].CurrentState = EFighterState::AttackStartup;
        Match->LoadState(Setup);
    };
    UTrainingOverlayWidget* Readout = NewObject<UTrainingOverlayWidget>(Match.operator->());
    Lab.SetDummyBehavior(EDummyBehavior::GuardAll);
    for (const int32 Move : {0, 3})
    {
        SeedHit(Move);
        Step();
        const FResolvedFrameHits& Hits = Match->GetResolvedHits();
        Readout->CaptureFrame(State, Hits, Match->GetBakedMoveset(0), Match->GetBakedMoveset(1));
        Test->TestTrue(TEXT("Guard All blocks and the HUD reads exact advantage"),
            Hits.Count == 1 && Hits.Hits[0].Outcome == EHitOutcome::Blocked && Readout->GetReadout(0).bHasAdvantage &&
            Readout->GetReadout(0).FrameAdvantage == (Move == 0 ? 1 : -1));
    }
    const uint16 Jab = InputBit(EInputBit::LP_1);
    Lab.ToggleRecord(0);
    Step(Jab);
    Step(0, 59);
    Lab.ToggleRecord(0);
    Test->TestEqual(TEXT("Slot 0 records exactly 60 raw frames"), Lab.GetRecordedFrames(0), 60);
    Lab.ToggleRecord(1);
    Step(0, 305);
    Test->TestEqual(TEXT("Recording stops at the 300-frame capacity"), Lab.GetRecordedFrames(1), 300);
    Lab.ToggleRecord(2);
    Step(Jab);
    Lab.ToggleRecord(2);
    Test->TestTrue(TEXT("Third slot is playable and random selection uses a non-empty slot"),
        Lab.GetRecordedFrames(2) == 1 && Lab.PlaySlot(2) && Lab.RandomSlotPlayback());
    Lab.ResetPositions(0);

    Lab.SetReversal(true);
    SeedHit(3);
    Step();
    const int32 StunFrames = State.Fighters[1].StunRemainingFrames;
    Test->TestTrue(TEXT("Reversal fixture has positive blockstun"), StunFrames > 1);
    if (StunFrames > 1)
    {
        Step(0, StunFrames - 1);
        Test->TestTrue(TEXT("Reversal waits until the last stun frame"), State.Fighters[1].StunRemainingFrames == 1);
        Step();
        Test->TestTrue(TEXT("Slot 0 jab begins exactly on blockstun exit"),
            State.Fighters[1].ActiveMoveID == 0 && State.Fighters[1].StateFrame == 0);
    }
    Lab.SetReversal(false);
    Lab.ResetPositions(0);
    Lab.SetDummyBehavior(EDummyBehavior::GuardAfterFirstHit);
    SeedHit(0);
    Step();
    Test->TestTrue(TEXT("Guard After First Hit allows the opening hit"), Match->GetResolvedHits().Count == 1 &&
        Match->GetResolvedHits().Hits[0].Outcome == EHitOutcome::Hit);
    Step(0, 27);
    auto Delayed = State;
    Delayed.Fighters[1].Position.X = FFixed32::FromInt(52);
    Delayed.Fighters[0] = Start.Fighters[0];
    Delayed.Fighters[0].ActiveMoveID = 0;
    Delayed.Fighters[0].StateFrame = 9;
    Delayed.Fighters[0].CurrentState = EFighterState::AttackStartup;
    Match->LoadState(Delayed);
    Step();
    Test->TestTrue(TEXT("Guard After First Hit blocks a delayed follow-up"), Match->GetResolvedHits().Count == 1 &&
        Match->GetResolvedHits().Hits[0].Outcome == EHitOutcome::Blocked);

    auto Down = Start;
    Down.Fighters[1].Health = 50;
    FGroundStateSolver::EnterGrounded(Down.Fighters[1], EGroundedOrientation::FaceUpFeetToward, {}, true);
    Match->LoadState(Down);
    Lab.SetDummyBehavior(EDummyBehavior::WakeupTechRollLeft);
    Lab.SaveLabState();
    Step();
    Test->TestTrue(TEXT("Dummy can tech roll during the impact window"),
        State.Fighters[1].ActiveWakeupOption == EWakeupOption::TechRollLeft);
    Test->TestTrue(TEXT("Lab load returns the identical knockdown snapshot"),
        Lab.LoadLabState() && ComputeSnapshotChecksum(Down) == ComputeSnapshotChecksum(State));
    Step(0, 110);
    Test->TestEqual(TEXT("Health refills after 90 actionable frames"), State.Fighters[1].Health, State.Fighters[1].MaxHealth);
    const uint32 Before = ComputeSnapshotChecksum(State);
    Match->FindComponentByClass<USimDebugRenderer>()->Draw(**Match);
    Test->TestEqual(TEXT("Drawing wireframes leaves simulation byte-identical"), ComputeSnapshotChecksum(State), Before);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSystem15TrainingTest, "BackyardBeatdown.System15.TrainingPIE",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSystem15TrainingTest::RunTest(const FString& Parameters)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    AFightingMatchManager* Match = World ? World->SpawnActor<AFightingMatchManager>() : nullptr;
    if (!TestNotNull(TEXT("Training fixture"), Match)) { return false; }
    Match->bIsTrainingMode = true;
    Match->FighterOneMoveset = Match->FighterTwoMoveset = MakeTestFighterMoveset(Match, true, true);
    auto* Stage = NewObject<UStageDataAsset>(Match);
    Stage->PolygonVertices = {FVector2D(-300, -300), FVector2D(300, -300), FVector2D(300, 300), FVector2D(-300, 300)};
    Stage->SegmentProperties.Init(EWallProperty::Standard, 4);
    Match->StageDataAsset = Stage;
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FVerifySystem15PIE(this, FPlatformTime::Seconds() + 30));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
