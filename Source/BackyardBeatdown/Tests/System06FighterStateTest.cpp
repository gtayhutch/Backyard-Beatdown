#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "TestFighterMoveset.h"
#include "../Presentation/FightingMatchManager.h"
#include "../SimCore/Combat/FighterStateMachine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/PlatformTime.h"
#include "Tests/AutomationEditorCommon.h"

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FVerifySystem06PIE, FAutomationTestBase*, Test, double, Deadline);

bool FVerifySystem06PIE::Update()
{
    UWorld* World = GEditor ? GEditor->PlayWorld : nullptr;
    if (!World || !World->HasBegunPlay() || World->WorldType != EWorldType::PIE)
    {
        if (FPlatformTime::Seconds() < Deadline)
        {
            return false;
        }
        Test->AddError(TEXT("PIE failed to start."));
        return true;
    }
    TActorIterator<AFightingMatchManager> Match(World);
    if (!Match || Match->GetBakedMoveset(0).Num() != 6)
    {
        Test->AddError(TEXT("The test moveset is unavailable."));
        return true;
    }
    const auto& State = Match->GetCurrentSnapshot();
    const auto& Fighter = State.Fighters[0];
    const FMatchStateSnapshot Start = FFightingSimulation{}.GetCurrentSnapshot();
    const uint16 Up = InputBit(EInputBit::Up);
    const uint16 Down = InputBit(EInputBit::Down);
    const uint16 Forward = InputBit(EInputBit::Right);
    const uint16 Back = InputBit(EInputBit::Left);
    const uint16 LP = InputBit(EInputBit::LP_1);
    const uint16 RP = InputBit(EInputBit::RP_2);
    const uint16 RK = InputBit(EInputBit::RK_4);
    const auto Step = [&Match](uint16 Mask, int32 Frames = 1, bool bResimulating = false)
    {
        for (int32 Index = 0; Index < Frames; ++Index)
        {
            Match->StepSimulation({{Mask, 0}, true}, bResimulating);
        }
    };
    const auto InState = [&Fighter](EFighterState Value, int32 Frame)
    {
        return Fighter.CurrentState == Value && Fighter.StateFrame == Frame;
    };

    Match->LoadState(Start);
    Step(Down, 4);
    Test->TestTrue(TEXT("Crouch transition lasts four frames"), InState(EFighterState::CrouchTransition, 3));
    Step(Down);
    Test->TestTrue(TEXT("Full crouch begins at frame zero"), InState(EFighterState::FullCrouch, 0));
    Step(0);
    Test->TestTrue(TEXT("Releasing crouch opens a seven-frame While Standing window"),
        InState(EFighterState::WhileStandingWindow, 0) && Fighter.WhileStandingTimer == 7);
    Step(0, 5);
    Step(RK);
    Test->TestTrue(TEXT("The last While Standing frame accepts WS4"), Fighter.ActiveMoveID == 4 && Fighter.StateFrame == 0);
    Match->LoadState(Start);
    Step(Down, 5); Step(0, 8); Step(RK);
    Test->TestEqual(TEXT("WS4 cannot fire outside its window"), Fighter.ActiveMoveID, -1);

    Match->LoadState(Start);
    Step(LP); Step(0, 9);
    Test->TestTrue(TEXT("Jab has ten startup frames"), InState(EFighterState::AttackStartup, 9));
    Step(RP);
    Test->TestTrue(TEXT("The jab becomes active on frame ten and queues the second strike"),
        InState(EFighterState::AttackActive, 10) && Fighter.QueuedStringMoveID == 1);
    FMatchStateSnapshot Queued{};
    Match->SaveState(Queued);
    Step(0, 2);
    Test->TestTrue(TEXT("Jab enters recovery on frame twelve"), InState(EFighterState::AttackRecovery, 12));
    Step(0);
    Test->TestTrue(TEXT("The second strike executes at frame thirteen and resets its frame"),
        InState(EFighterState::AttackStartup, 0) && Fighter.ActiveMoveID == 1);
    Step(0, 11); Step(Down | RK);
    Test->TestEqual(TEXT("Down plus four queues the low ender"), Fighter.QueuedStringMoveID, 2);
    Step(0);
    Test->TestTrue(TEXT("The low ender begins at frame zero"), InState(EFighterState::AttackStartup, 0) && Fighter.ActiveMoveID == 2);
    const uint32 EnderHash = ComputeSnapshotChecksum(State);
    Match->LoadState(Queued);
    Step(0, 14, true); Step(Down | RK, 1, true); Step(0, 1, true);
    Test->TestEqual(TEXT("Queued string replay is byte-identical"), ComputeSnapshotChecksum(State), EnderHash);
    Step(0, Match->GetBakedMoveset(0).GetMove(2)->TotalFrames());
    Test->TestTrue(TEXT("The completed string returns to idle"), InState(EFighterState::Idle, 0) && Fighter.ActiveMoveID < 0);

    Match->LoadState(Start);
    Step(Down | Forward | LP);
    Test->TestEqual(TEXT("Down-forward plus left punch starts the directional mid"), Fighter.ActiveMoveID, 3);
    Step(0, 28); Step(LP);
    Test->TestTrue(TEXT("A jab pressed during late recovery stays buffered"),
        Fighter.ActiveMoveID == 3 && Fighter.InputBuffer.PendingAction.Buttons == 1);
    Step(LP, 4);
    Test->TestTrue(TEXT("The buffered jab fires on the first actionable frame"),
        InState(EFighterState::AttackStartup, 0) && Fighter.ActiveMoveID == 0);

    Match->LoadState(Start);
    Step(Back); Step(0); Step(Back, 4);
    Test->TestTrue(TEXT("Back double tap starts backdash"), Fighter.CurrentState == EFighterState::Backdash);
    Step(Down);
    Test->TestTrue(TEXT("KBD cancel clears backdash movement and crouches"),
        Fighter.CurrentState == EFighterState::CrouchTransition && Fighter.Velocity.GetXY() == FFixedVec2{});
    Step(Back); Step(0); Step(Back);
    Test->TestTrue(TEXT("A fresh double tap restarts backdash"), Fighter.CurrentState == EFighterState::Backdash);
    Match->LoadState(Start);
    Step(Forward); Step(0); Step(Forward, 18);
    Test->TestTrue(TEXT("Forward dash transitions into running with an 18-frame streak"),
        Fighter.CurrentState == EFighterState::WhileRunning && Fighter.ForwardRunFrames == 18);

    Match->LoadState(Start);
    Step(Up); Step(0);
    Test->TestTrue(TEXT("Background tap selects a facing-locked sidestep"),
        Fighter.CurrentState == EFighterState::SidestepRight && !CanAutoFace(Fighter.CurrentState));
    Step(Up, 30);
    Test->TestTrue(TEXT("Double-tap hold enters a continuous sidewalk"), Fighter.CurrentState == EFighterState::SidewalkRight);

    FMatchStateSnapshot Stunned = Start;
    FFighterStateMachine::EnterHitstun(Stunned.Fighters[0], 3);
    Match->LoadState(Stunned);
    Step(LP); Step(0);
    Test->TestTrue(TEXT("Hitstun holds the action buffer until its last frame"),
        Fighter.CurrentState == EFighterState::Hitstun && Fighter.StunRemainingFrames == 1);
    Step(0);
    Test->TestTrue(TEXT("The buffered attack starts on stun completion"), Fighter.ActiveMoveID == 0 && Fighter.StateFrame == 0);

    auto Backturned = Start;
    Backturned.Fighters[0].FacingYaw = FFixed32::FromInt(150);
    Backturned.Fighters[0].bLockFacingYaw = true;
    Match->LoadState(Backturned);
    Step(LP);
    Test->TestTrue(TEXT("A locked fighter facing 150 degrees away uses backturned context"),
        Fighter.bIsBackturned && Fighter.ActiveMoveID < 0 && Fighter.FacingYaw == FFixed32::FromInt(150));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSystem06FighterStateTest, "BackyardBeatdown.System06.FighterState",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSystem06FighterStateTest::RunTest(const FString&)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (!TestNotNull(TEXT("Transient PIE map"), World))
    {
        return false;
    }
    World->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
    auto* Match = World->SpawnActor<AFightingMatchManager>();
    Match->FighterOneMoveset = MakeTestFighterMoveset(Match);
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FVerifySystem06PIE(this, FPlatformTime::Seconds() + 30));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
