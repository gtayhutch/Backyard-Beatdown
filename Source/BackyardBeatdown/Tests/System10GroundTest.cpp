#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "TestFighterMoveset.h"
#include "../Presentation/FightingMatchManager.h"
#include "../SimCore/Combat/FighterStateMachine.h"
#include "../SimCore/Combat/GroundStateSolver.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/PlatformTime.h"
#include "Tests/AutomationEditorCommon.h"

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FVerifySystem10PIE, FAutomationTestBase*, Test, double, Deadline);

bool FVerifySystem10PIE::Update()
{
    UWorld* World = GEditor ? GEditor->PlayWorld : nullptr;
    if (!World || !World->HasBegunPlay())
    {
        if (FPlatformTime::Seconds() < Deadline) { return false; }
        Test->AddError(TEXT("PIE failed to start."));
        return true;
    }
    TActorIterator<AFightingMatchManager> Match(World);
    if (!Match || Match->GetBakedMoveset(0).Num() != 13)
    {
        Test->AddError(TEXT("Ground test moves are missing."));
        return true;
    }
    const auto& State = Match->GetCurrentSnapshot();
    const auto& Defender = State.Fighters[1];
    const auto Step = [&Match](uint16 P1 = 0, uint16 P2 = 0, int32 Count = 1, bool bReplay = false)
    {
        for (int32 Frame = 0; Frame < Count; ++Frame)
        {
            Match->StepSimulation({{P1, P2}, true}, bReplay);
        }
    };
    const auto SetAttack = [&Match](FFighterSimState& Fighter, int32 ID)
    {
        Fighter.CurrentState = EFighterState::AttackStartup;
        Fighter.ActiveMoveID = ID;
        Fighter.StateFrame = Match->GetBakedMoveset(0).GetMove(ID)->StartupFrames - 1;
        Fighter.LandedHitIDMask = 0;
    };
    const uint16 LP = InputBit(EInputBit::LP_1);
    const uint16 LK = InputBit(EInputBit::LK_3), RK = InputBit(EInputBit::RK_4);
    const uint16 Back = InputBit(EInputBit::Right), Up = InputBit(EInputBit::Up), Down = InputBit(EInputBit::Down);
    FMatchStateSnapshot Start = FFightingSimulation{}.GetCurrentSnapshot();
    Start.Fighters[0].Position.X = FFixed32::FromInt(-52);
    Start.Fighters[1].Position.X = FFixed32::FromInt(52);

    auto Landing = Start;
    FFighterStateMachine::EnterLaunch(Landing.Fighters[1], {{}, {}, FFixed32::FromInt(-2)});
    Landing.Fighters[1].Position.Z = FFixed32::FromInt(1);
    SetAttack(Landing.Fighters[0], 0);
    Match->LoadState(Landing);
    Step(0, LP);
    Test->TestTrue(TEXT("Tech starts on impact and ignores an overlapping strike"),
        Defender.CurrentState == EFighterState::Wakeup && Defender.ActiveWakeupOption == EWakeupOption::TechRollLeft &&
        Defender.bIsInvulnerableToStrikes && Defender.bIsInvulnerableToThrows && Match->GetFrameHits().Count == 0);
    Step(0, 0, 14);
    Test->TestTrue(TEXT("Tech grants invulnerability through frame fourteen"),
        Defender.StateFrame == 14 && Defender.bIsInvulnerableToStrikes && Defender.bIsInvulnerableToThrows);
    Step();
    Test->TestTrue(TEXT("Tech loses invulnerability on frame fifteen"), Defender.StateFrame == 15 &&
        !Defender.bIsInvulnerableToStrikes && !Defender.bIsInvulnerableToThrows);
    Step(0, 0, 3);
    const auto Face = FCombatAxisSolver::BuildAxis(Defender.Position.GetXY(), State.Fighters[0].Position.GetXY(), Defender.SavedForwardAxis);
    Test->TestTrue(TEXT("Tech exits idle facing the opponent on frame eighteen"),
        Defender.CurrentState == EFighterState::Idle && Defender.StateFrame == 0 && Defender.FacingYaw == Face.AngleToOpponentDeg);
    Match->LoadState(Landing);
    Step(0, LK);
    Test->TestTrue(TEXT("Kick button selects the opposite tech direction"), Defender.ActiveWakeupOption == EWakeupOption::TechRollRight);

    FMatchStateSnapshot Posed[4];
    for (uint8 Index = 0; Index < 4; ++Index)
    {
        const EGroundedOrientation Orientation = static_cast<EGroundedOrientation>(Index);
        Posed[Index] = Start;
        FGroundStateSolver::EnterGrounded(Posed[Index].Fighters[1], Orientation, {}, false);
        Match->LoadState(Posed[Index]);
        Step(0, 0, 20);
        Test->TestTrue(FString::Printf(TEXT("Orientation %d persists while staying down"), Index),
            Defender.CurrentState == EFighterState::Grounded && Defender.GroundOrientation == Orientation);
        Step(0, LK | RK);
        if (Index == 0)
        {
            Test->TestTrue(TEXT("Spring kick leaps from face-up feet-toward"),
                Defender.ActiveWakeupOption == EWakeupOption::SpringKick && Defender.ActiveMoveID == 12 &&
                Defender.Position.Z > FFixed32{});
        }
        else
        {
            Test->TestTrue(TEXT("Spring kick is gated in other orientations"), Defender.CurrentState == EFighterState::Grounded);
        }
    }

    Match->LoadState(Posed[0]);
    Step(0, Up, 15);
    Test->TestTrue(TEXT("Normal wakeup stays locked for the impact recovery"), Defender.CurrentState == EFighterState::Grounded);
    Step(0, Up);
    Test->TestTrue(TEXT("Up starts Quick Stand when recovery opens"), Defender.ActiveWakeupOption == EWakeupOption::QuickStand);
    Step(0, Back, 6);
    Test->TestTrue(TEXT("Quick Stand may guard from frame six"), FGroundStateSolver::CanGuardDuringWakeup(Defender));
    Step(0, 0, 6);
    Test->TestTrue(TEXT("Quick Stand completes on frame twelve"), Defender.CurrentState == EFighterState::Idle);

    Match->LoadState(Posed[0]);
    Step(0, Back, 16); Step(0, Back, 14);
    Test->TestTrue(TEXT("Back roll retreats without guarding through frame fourteen"),
        Defender.ActiveWakeupOption == EWakeupOption::BackRoll && Defender.Position.X > FFixed32::FromInt(115) &&
        !FGroundStateSolver::CanGuardDuringWakeup(Defender));
    Step(0, Back);
    Test->TestTrue(TEXT("Back roll can guard on frame fifteen"), FGroundStateSolver::CanGuardDuringWakeup(Defender));
    const uint16 Kicks[]{LK, RK, uint16(Down | LK)};
    const EWakeupOption Options[]{EWakeupOption::WakeupLowKick, EWakeupOption::WakeupMidKick, EWakeupOption::AnkleKick};
    for (int32 Index = 0; Index < 3; ++Index)
    {
        Match->LoadState(Posed[0]);
        Step(0, 0, 16); Step(0, Kicks[Index]);
        Test->TestTrue(FString::Printf(TEXT("Wakeup kick %d enters its baked attack"), Index),
            Defender.ActiveWakeupOption == Options[Index] && Defender.ActiveMoveID == 9 + Index);
    }

    auto Strike = Posed[0];
    SetAttack(Strike.Fighters[0], 3);
    Match->LoadState(Strike);
    Step();
    Test->TestTrue(TEXT("An ordinary mid whiffs over a grounded defender"),
        Defender.Health == 180 && Match->GetFrameHits().Count == 0);
    SetAttack(Strike.Fighters[0], 8);
    Match->LoadState(Strike);
    Step();
    Test->TestTrue(TEXT("First OTG hit scales to 80% and flips the orientation"),
        Defender.Health == 164 && Defender.ConsecutiveOTGHits == 1 &&
        Defender.GroundOrientation == EGroundedOrientation::FaceDownFeetToward);
    FMatchStateSnapshot FirstOTG;
    Match->SaveState(FirstOTG);
    SetAttack(FirstOTG.Fighters[0], 8);
    Match->LoadState(FirstOTG);
    Step();
    Test->TestTrue(TEXT("A second OTG hit increases ground separation"),
        Defender.ConsecutiveOTGHits == 2 && Defender.HitPushVelocity.Length() == FFixed32::FromInt(18));
    Step(0, 0, 10);
    Test->TestTrue(TEXT("The second ground push moves the defender safely out of repeat range"),
        (Defender.Position.GetXY() - State.Fighters[0].Position.GetXY()).Length() > FFixed32::FromInt(175));
    const uint32 Expected = ComputeSnapshotChecksum(State);
    Match->LoadState(FirstOTG);
    Step(0, 0, 11, true);
    Test->TestEqual(TEXT("OTG state and slide replay byte-identically"), ComputeSnapshotChecksum(State), Expected);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSystem10GroundTest, "BackyardBeatdown.System10.GroundStates",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSystem10GroundTest::RunTest(const FString&)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (!TestNotNull(TEXT("Transient PIE map"), World)) { return false; }
    World->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
    auto* Match = World->SpawnActor<AFightingMatchManager>();
    Match->FighterOneMoveset = MakeTestFighterMoveset(Match, true, true);
    Match->FighterTwoMoveset = MakeTestFighterMoveset(Match, true, true);
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FVerifySystem10PIE(this, FPlatformTime::Seconds() + 30));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
