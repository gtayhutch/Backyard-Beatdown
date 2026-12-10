#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "TestFighterMoveset.h"
#include "../Data/StageDataAsset.h"
#include "../Data/ThrowDataAsset.h"
#include "../Presentation/FightingMatchManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/PlatformTime.h"
#include "Tests/AutomationEditorCommon.h"

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FVerifySystem09PIE, FAutomationTestBase*, Test, double, Deadline);

bool FVerifySystem09PIE::Update()
{
    UWorld* World = GEditor ? GEditor->PlayWorld : nullptr;
    if (!World || !World->HasBegunPlay())
    {
        if (FPlatformTime::Seconds() < Deadline) { return false; }
        Test->AddError(TEXT("PIE failed to start."));
        return true;
    }
    TActorIterator<AFightingMatchManager> Match(World);
    if (!Match || Match->GetBakedMoveset(0).NumThrows() != 3)
    {
        Test->AddError(TEXT("Test throw data is missing."));
        return true;
    }
    const uint16 LP = InputBit(EInputBit::LP_1), RP = InputBit(EInputBit::RP_2), LK = InputBit(EInputBit::LK_3);
    const uint16 Right = InputBit(EInputBit::Right), Down = InputBit(EInputBit::Down);
    const uint16 Command = Right | LP | RP;
    const uint16 Generic = LP | LK;
    const auto& State = Match->GetCurrentSnapshot();
    const auto& Lock = State.ThrowLock;
    const auto Step = [&Match](uint16 P1, uint16 P2, int32 Count = 1, bool bReplay = false)
    {
        for (int32 Index = 0; Index < Count; ++Index)
        {
            Match->StepSimulation({{P1, P2}, true}, bReplay);
        }
    };
    FMatchStateSnapshot Start = FFightingSimulation{}.GetCurrentSnapshot();
    Start.Fighters[0].Position.X = FFixed32::FromInt(-52);
    Start.Fighters[1].Position.X = FFixed32::FromInt(52);
    const auto Grab = [&Match, &Step](const FMatchStateSnapshot& Setup, uint16 Input, uint16 Defense = 0)
    {
        Match->LoadState(Setup);
        Step(Input, Defense);
        Step(0, Defense, 12);
    };

    FMatchStateSnapshot PreHeld = Start;
    FInputRingBuffer& HeldInput = PreHeld.Fighters[1].InputBuffer;
    HeldInput.Push(LP | RP, PreHeld.Fighters[1].SavedForwardAxis, PreHeld.CameraRightAxis);
    HeldInput.ConsumeBufferedAction();
    Grab(PreHeld, Command, LP | RP);
    Test->TestTrue(TEXT("The command throw locks both fighters at frame zero"),
        Lock.bActive && Lock.LockFrame == 0 && Lock.ThrowID == 1);
    Step(0, LP | RP, 65);
    Test->TestTrue(TEXT("Held buttons cannot break, and the completed throw side switches for 42 damage"),
        !Lock.bActive && State.Fighters[1].CurrentState == EFighterState::Grounded && State.Fighters[1].Health == 138 &&
        State.Fighters[0].Position.X > State.Fighters[1].Position.X);

    Grab(Start, Command);
    Step(0, 0, 11);
    FMatchStateSnapshot PreBreak;
    Match->SaveState(PreBreak);
    Step(0, LP | RP);
    const uint32 BreakHash = ComputeSnapshotChecksum(State);
    Test->TestTrue(TEXT("Fresh 1+2 on frame 12 breaks instantly with zero damage"),
        !Lock.bActive && State.Fighters[1].CurrentState == EFighterState::ThrowBreak && State.Fighters[1].Health == 180);
    Match->LoadState(PreBreak);
    Step(0, LP | RP, 1, true);
    Test->TestEqual(TEXT("Throw break replays byte-identically"), ComputeSnapshotChecksum(State), BreakHash);
    const FFixed32 OldSpacing = (State.Fighters[1].Position.GetXY() - State.Fighters[0].Position.GetXY()).Length();
    Step(0, 0);
    Test->TestTrue(TEXT("Tech separates both fighters"),
        (State.Fighters[1].Position.GetXY() - State.Fighters[0].Position.GetXY()).Length() > OldSpacing);

    Grab(Start, Command);
    Step(0, 0, 17); Step(0, LP, 2); Step(0, LP | RP);
    Test->TestTrue(TEXT("A staggered chord can break on the inclusive last frame"), !Lock.bActive);
    Grab(Start, Command);
    Step(0, 0, 20); Step(0, LP | RP);
    Test->TestTrue(TEXT("Frame 21 is too late to break"), Lock.bActive);
    Grab(Start, Command);
    Step(0, 0, 4); Step(0, LP); Step(0, 0, 8); Step(0, LP | RP);
    Test->TestTrue(TEXT("The wrong first attempt locks out later correct input"), Lock.bActive && Lock.bBreakFailed);

    FMatchStateSnapshot Crouched = Start;
    Crouched.Fighters[1].CurrentState = EFighterState::FullCrouch;
    Grab(Crouched, Generic, Down);
    Test->TestFalse(TEXT("Standing throw whiffs against full crouch"), Lock.bActive);
    Grab(Crouched, Down | Generic, Down);
    Test->TestTrue(TEXT("A dedicated crouch throw catches the crouching defender"), Lock.bActive && Lock.ThrowID == 2);

    FMatchStateSnapshot Behind = Start;
    Behind.Fighters[1].bLockFacingYaw = true;
    Behind.Fighters[1].FacingYaw = {};
    Grab(Behind, Generic);
    Test->TestTrue(TEXT("A throw from behind becomes unbreakable"), Lock.bActive &&
        Lock.EffectiveBreak == EThrowBreakButton::Unbreakable);
    Step(0, LP);
    Test->TestTrue(TEXT("The unbreakable throw ignores fresh break input"), Lock.bActive && !Lock.bBreakAttempted);

    FMatchStateSnapshot Counter = Start;
    Counter.Fighters[1].CurrentState = EFighterState::AttackStartup;
    Counter.Fighters[1].ActiveMoveID = 7;
    Grab(Counter, Command);
    Test->TestTrue(TEXT("A throw catches Power Crush and shortens the break window"),
        Lock.bActive && Lock.EffectiveBreakWindow == 14);

    FMatchStateSnapshot AtWall = Start;
    AtWall.Fighters[0].Position.X = FFixed32::FromInt(281);
    AtWall.Fighters[1].Position.X = FFixed32::FromInt(361);
    Grab(AtWall, Command);
    const FBakedStage& Stage = Match->GetBakedStage();
    const FFixed32 Radius = FMovementConfig{}.PushRadius;
    const auto Inside = [&State, &Stage, Radius]()
    {
        return FStageCollisionSolver::ContainsCylinder(Stage, State.Fighters[0].Position.GetXY(), Radius) &&
            FStageCollisionSolver::ContainsCylinder(Stage, State.Fighters[1].Position.GetXY(), Radius);
    };
    Test->TestTrue(TEXT("Both fighters fit at the wall with exact locked spacing"), Lock.bActive && Inside() &&
        (State.Fighters[1].Position.GetXY() - State.Fighters[0].Position.GetXY()).Length() == FFixed32::FromInt(85));
    Step(0, 0, 65);
    Test->TestTrue(TEXT("Wall-side throw completion remains inside the stage"),
        !Lock.bActive && Inside() && State.Fighters[0].Position.X > State.Fighters[1].Position.X);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSystem09ThrowTest, "BackyardBeatdown.System09.Throws",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSystem09ThrowTest::RunTest(const FString&)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (!TestNotNull(TEXT("Transient PIE map"), World)) { return false; }
    World->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
    auto* Match = World->SpawnActor<AFightingMatchManager>();
    Match->FighterOneMoveset = MakeTestFighterMoveset(Match, true);
    Match->FighterTwoMoveset = MakeTestFighterMoveset(Match, true);
    auto* Data = Match->FighterOneMoveset.Get();
    auto* Generic = NewObject<UThrowDataAsset>(Data);
    auto* Command = NewObject<UThrowDataAsset>(Data);
    auto* Crouch = NewObject<UThrowDataAsset>(Data);
    Command->RequiredDirection = 6;
    Command->RequiredButtonMask = 3;
    Command->Category = EThrowCategory::Command;
    Command->BreakButton = EThrowBreakButton::Both_12;
    Command->Damage = 42;
    Command->bSideSwitchOnComplete = true;
    Crouch->RequiredDirection = 2;
    Crouch->Category = EThrowCategory::CrouchThrow;
    Crouch->BreakButton = EThrowBreakButton::LP_1;
    Crouch->Damage = 30;
    Crouch->EndKnockdownOrientation = 3;
    Data->Throws = {Generic, Command, Crouch};
    auto* Stage = NewObject<UStageDataAsset>(Match);
    Stage->PolygonVertices = {{-400, -300}, {400, -300}, {400, 300}, {-400, 300}};
    Stage->SegmentProperties.Init(EWallProperty::Standard, 4);
    Match->StageDataAsset = Stage;
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FVerifySystem09PIE(this, FPlatformTime::Seconds() + 30));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
