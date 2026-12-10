#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "TestFighterMoveset.h"
#include "../Data/StageDataAsset.h"
#include "../Presentation/FightingMatchManager.h"
#include "../SimCore/Combat/FighterStateMachine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/PlatformTime.h"
#include "Tests/AutomationEditorCommon.h"

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FVerifySystem08PIE, FAutomationTestBase*, Test, double, Deadline);

bool FVerifySystem08PIE::Update()
{
    UWorld* World = GEditor ? GEditor->PlayWorld : nullptr;
    if (!World || !World->HasBegunPlay())
    {
        if (FPlatformTime::Seconds() < Deadline)
        {
            return false;
        }
        Test->AddError(TEXT("PIE failed to start."));
        return true;
    }
    TActorIterator<AFightingMatchManager> Match(World);
    if (!Match || Match->GetBakedMoveset(0).Num() != 8)
    {
        Test->AddError(TEXT("Combat test assets are missing."));
        return true;
    }
    const auto Point = [](int32 X, int32 Y, int32 Z)
    {
        return FFixedVec3{FFixed32::FromInt(X), FFixed32::FromInt(Y), FFixed32::FromInt(Z)};
    };
    const uint16 Back = InputBit(EInputBit::Right);
    const uint16 Down = InputBit(EInputBit::Down);
    FMatchStateSnapshot Close = FFightingSimulation{}.GetCurrentSnapshot();
    Close.Fighters[0].Position = Point(-52, 0, 0);
    Close.Fighters[1].Position = Point(52, 0, 0);
    const auto& State = Match->GetCurrentSnapshot();
    const auto SetAttack = [&Match](FFighterSimState& Fighter, int32 Move, int32 Frame)
    {
        Fighter.CurrentState = EFighterState::AttackStartup;
        Fighter.ActiveMoveID = Move;
        Fighter.StateFrame = Frame >= 0 ? Frame : Match->GetBakedMoveset(0).GetMove(Move)->StartupFrames - 1;
        Fighter.LandedHitIDMask = 0;
    };
    const auto Step = [&Match](uint16 Input = 0)
    {
        Match->StepSimulation({{0, Input}, true}, false);
        const FResolvedFrameHits& Resolved = Match->GetResolvedHits();
        return Resolved.Count > 0 ? Resolved.Hits[0] : FResolvedHitResult{};
    };
    FMatchStateSnapshot Scenario = Close;
    SetAttack(Scenario.Fighters[0], 0, -1);
    Match->LoadState(Scenario);
    const FResolvedHitResult Block = Step(Back);
    Test->TestTrue(TEXT("Back guards the jab without damage and grants +1"),
        Block.Outcome == EHitOutcome::Blocked && Block.Damage == 0 && Block.StunFrames == 18);
    for (int32 Index = 0; Index < 17; ++Index)
    {
        Step();
    }
    Test->TestTrue(TEXT("A plus-one attacker is actionable one frame earlier"),
        State.Fighters[0].CurrentState == EFighterState::Idle && State.Fighters[1].StunRemainingFrames == 1);
    Step();
    Test->TestTrue(TEXT("Defender recovers on the next frame"), State.Fighters[1].CurrentState == EFighterState::Idle);

    Scenario = Close;
    SetAttack(Scenario.Fighters[0], 2, -1);
    Match->LoadState(Scenario);
    Test->TestTrue(TEXT("Low hits standing guard"), Step(Back).Outcome == EHitOutcome::Hit);
    Match->LoadState(Scenario);
    Test->TestTrue(TEXT("Down-back blocks a low"), Step(Back | Down).Outcome == EHitOutcome::Blocked);

    Scenario = Close;
    SetAttack(Scenario.Fighters[0], 5, -1);
    SetAttack(Scenario.Fighters[1], 3, 3);
    Match->LoadState(Scenario);
    const FResolvedHitResult Counter = Step();
    Test->TestTrue(TEXT("A counter hit applies 120% damage and the alternate launch"),
        Counter.Outcome == EHitOutcome::CounterHit && Counter.Damage == 14 &&
        State.Fighters[1].CurrentState == EFighterState::AirborneLaunch &&
        State.Fighters[1].Velocity.Z == FFixed32::FromInt(11));

    Scenario = Close;
    SetAttack(Scenario.Fighters[0], 3, -1);
    SetAttack(Scenario.Fighters[1], 7, 9);
    Match->LoadState(Scenario);
    const FResolvedHitResult Absorbed = Step();
    Test->TestTrue(TEXT("Armor absorbs a mid into gray health without interrupting the move"),
        Absorbed.Outcome == EHitOutcome::PowerCrushAbsorbed && State.Fighters[1].RecoverableHealth == 12 &&
        State.Fighters[1].CurrentState == EFighterState::AttackStartup && State.Fighters[1].StateFrame == 10);
    SetAttack(Scenario.Fighters[0], 2, -1);
    Match->LoadState(Scenario);
    Test->TestTrue(TEXT("A low breaks active armor"), Step().Outcome == EHitOutcome::CounterHit &&
        State.Fighters[1].CurrentState == EFighterState::CounterHitStun);

    Scenario = Close;
    Scenario.Fighters[1].CurrentState = EFighterState::CrouchTransition;
    SetAttack(Scenario.Fighters[0], 6, -1);
    Match->LoadState(Scenario);
    const auto Launch = Step(Down);
    Test->TestTrue(TEXT("The launcher starts a full-damage juggle"), Launch.ScalePercent == 100 &&
        State.Fighters[1].CurrentState == EFighterState::AirborneLaunch);
    const int32 Moves[]{0, 7, 3, 7};
    const int32 Scales[]{70, 50, 40, 30};
    for (int32 Index = 0; Index < 4; ++Index)
    {
        Match->SaveState(Scenario);
        Scenario.Fighters[0].Position = Close.Fighters[0].Position;
        Scenario.Fighters[1].Position = Point(52, 0, 28);
        SetAttack(Scenario.Fighters[0], Moves[Index], -1);
        Match->LoadState(Scenario);
        const FResolvedHitResult Juggle = Step();
        Test->TestEqual(FString::Printf(TEXT("Juggle hit %d scales"), Index + 2), Juggle.ScalePercent, Scales[Index]);
        Test->TestEqual(FString::Printf(TEXT("Tornado is available once, check %d"), Index), Juggle.bTornado, Index == 1);
    }
    for (int32 Index = 0; Index < 70; ++Index)
    {
        Step();
    }
    Test->TestTrue(TEXT("Landing clears the aerial combo"), State.Fighters[1].ComboState.HitCount == 0);

    Scenario = Close;
    Scenario.Fighters[0].Position = Point(256, 0, 0);
    Scenario.Fighters[1].Position = Point(360, 0, 0);
    SetAttack(Scenario.Fighters[0], 7, -1);
    SetAttack(Scenario.Fighters[1], 3, 2);
    Match->LoadState(Scenario);
    Test->TestTrue(TEXT("A flush armored strike splats near a wall"), Step().bWallSplat &&
        State.Fighters[1].CurrentState == EFighterState::WallSplat && State.Fighters[1].StunRemainingFrames == 36);
    for (int32 Index = 0; Index < 36; ++Index)
    {
        Step();
    }
    Test->TestTrue(TEXT("Wall splat expires into knockdown"), State.Fighters[1].CurrentState == EFighterState::Grounded);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSystem08ResolutionTest, "BackyardBeatdown.System08.CombatResolution",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSystem08ResolutionTest::RunTest(const FString&)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (!TestNotNull(TEXT("Transient PIE map"), World)) { return false; }
    World->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
    auto* Match = World->SpawnActor<AFightingMatchManager>();
    Match->FighterOneMoveset = MakeTestFighterMoveset(Match, true);
    Match->FighterTwoMoveset = MakeTestFighterMoveset(Match, true);
    auto* Stage = NewObject<UStageDataAsset>(Match);
    Stage->PolygonVertices = {{-400, -300}, {400, -300}, {400, 300}, {-400, 300}};
    Stage->SegmentProperties.Init(EWallProperty::Standard, 4);
    Match->StageDataAsset = Stage;
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FVerifySystem08PIE(this, FPlatformTime::Seconds() + 30));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
