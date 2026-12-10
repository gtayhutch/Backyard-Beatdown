#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "../Presentation/FighterInputBridge.h"
#include "../Presentation/FightingMatchManager.h"
#include "../Presentation/CombatTestGameMode.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/PlatformTime.h"
#include "InputKeyEventArgs.h"
#include "Tests/AutomationEditorCommon.h"

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FVerifySystem04PIE, FAutomationTestBase*, Test, double, Deadline);

bool FVerifySystem04PIE::Update()
{
    UWorld* World = GEditor ? GEditor->PlayWorld : nullptr;
    if (!World || !World->HasBegunPlay() || World->WorldType != EWorldType::PIE)
    {
        if (FPlatformTime::Seconds() < Deadline)
        {
            return false;
        }
        Test->AddError(TEXT("Play In Editor did not start."));
        return true;
    }
    TActorIterator<AFightingMatchManager> Manager(World);
    APlayerController* Controller = World->GetFirstPlayerController();
    if (!Manager || !Controller || !Manager->GetInputBridge()->Install(*Controller))
    {
        Test->AddError(TEXT("The PIE player could not install the Enhanced Input contexts."));
        return true;
    }
    Controller->PlayerTick(static_cast<float>(kFixedDeltaSeconds));
    const auto SendKey = [Controller](const FKey& Key, EInputEvent Event)
    {
        Controller->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0), Key, Event,
            Event == IE_Pressed ? 1.0f : 0.0f, false, FPlatformTime::Cycles64()));
    };
    SendKey(EKeys::D, IE_Pressed);
    SendKey(EKeys::NumPadFour, IE_Pressed);
    SendKey(EKeys::Gamepad_DPad_Left, IE_Pressed);
    Controller->PlayerTick(static_cast<float>(kFixedDeltaSeconds));
    const FFrameInputPair Live = Manager->GetInputBridge()->ReadInput();
    Test->TestTrue(FString::Printf(TEXT("Shared keyboard and gamepad send separate player masks through Enhanced Input (%u/%u)"),
        Live.PlayerInput[0], Live.PlayerInput[1]),
        Live.bScreenRelative && Live.PlayerInput[0] == InputBit(EInputBit::Right) &&
        Live.PlayerInput[1] == (InputBit(EInputBit::LP_1) | InputBit(EInputBit::Left)));
    SendKey(EKeys::D, IE_Released);
    SendKey(EKeys::NumPadFour, IE_Released);
    SendKey(EKeys::Gamepad_DPad_Left, IE_Released);
    Controller->PlayerTick(static_cast<float>(kFixedDeltaSeconds));

    const FMatchStateSnapshot Start = FFightingSimulation{}.GetCurrentSnapshot();
    Manager->LoadState(Start);
    const auto Step = [&Manager](uint16 Mask, int32 Frames = 1, bool bResimulating = false)
    {
        for (int32 Index = 0; Index < Frames; ++Index)
        {
            Manager->StepSimulation({{Mask, 0}, true}, bResimulating);
        }
    };
    const auto& State = Manager->GetCurrentSnapshot();
    const auto& Buffer = State.Fighters[0].InputBuffer;
    const uint16 Left = InputBit(EInputBit::Left);
    const uint16 Right = InputBit(EInputBit::Right);
    const uint16 Up = InputBit(EInputBit::Up);
    const uint16 Down = InputBit(EInputBit::Down);
    const uint16 LP = InputBit(EInputBit::LP_1);
    const uint16 RP = InputBit(EInputBit::RP_2);
    Step(Left | Right | Up | Down);
    Test->TestTrue(TEXT("Opposed directions clean to neutral"), Buffer.GetFrame().NumpadDir == ENumpadDir::Neutral);
    Step(LP, 2);
    Step(LP | RP);
    Test->TestTrue(TEXT("Staggered presses combine once while the first limb remains held"),
        Buffer.GetCombinedButtons() == 3 && Buffer.PendingAction.Buttons == 3);
    Step(LP | RP);
    Test->TestTrue(TEXT("Holding a chord does not repeat its press edge"), Buffer.GetCombinedButtons() == 0);
    FInputRingBuffer Consumed = Buffer;
    Consumed.ConsumeBufferedAction();
    Consumed.Push(LP | InputBit(EInputBit::LK_3), Start.Fighters[0].SavedForwardAxis, Start.CameraRightAxis);
    Test->TestTrue(TEXT("A consumed held limb cannot join another chord"), Consumed.GetCombinedButtons() == 4);
    Step(0, 10);
    Test->TestEqual(TEXT("An action remains available on its twelfth frame"), Buffer.PendingAction.RemainingBufferFrames, 1);
    Step(0);
    Test->TestEqual(TEXT("The action expires on the following frame"), Buffer.PendingAction.RemainingBufferFrames, 0);

    Manager->LoadState(Start);
    Step(Right); Step(0); Step(Right);
    Test->TestTrue(TEXT("Forward double tap recognizes and dispatches dash"),
        Buffer.Matches({EMotionType::DoubleTapForward}) && State.Fighters[0].SpatialMove == ESpatialMove::DashForward);
    Manager->LoadState(Start);
    Step(Left); Step(0); Step(Left);
    Test->TestTrue(TEXT("Back double tap recognizes and dispatches backdash"),
        Buffer.Matches({EMotionType::DoubleTapBack}) && State.Fighters[0].SpatialMove == ESpatialMove::Backdash);
    Manager->LoadState(Start);
    Step(Down); Step(Down | Right); Step(Right | LP);
    Test->TestTrue(TEXT("Quarter-circle forward is captured with the action"),
        (Buffer.PendingAction.MotionMask & MotionBit(EMotionType::QCF)) != 0);
    Step(0); Step(Down); Step(Down | Left); Step(Left | RP);
    Test->TestTrue(TEXT("Quarter-circle back is captured with the action"),
        (Buffer.PendingAction.MotionMask & MotionBit(EMotionType::QCB)) != 0);
    Manager->LoadState(Start);
    Step(Up, 3); Step(0);
    Test->TestTrue(TEXT("Releasing a short Up press dispatches the background sidestep"),
        Buffer.TapDirection(ENumpadDir::Up) && State.Fighters[0].SpatialMove == ESpatialMove::Sidestep);
    Manager->LoadState(Start);
    Step(Down, 2); Step(0); Step(Down, 40);
    Test->TestTrue(TEXT("Double-tap holding Down continues the foreground sidewalk past the motion window"),
        State.Fighters[0].SpatialMove == ESpatialMove::Sidewalk);
    Manager->LoadState(Start);
    Step(Right); Step(0); Step(Down); Step(Down | Right | RP);
    Test->TestTrue(TEXT("Crouch dash and exact-frame diagonal plus RP are recognized"),
        (Buffer.PendingAction.MotionMask & MotionBit(EMotionType::CrouchDash)) != 0 &&
        Buffer.Matches({EMotionType::JustFrame, ENumpadDir::DownForward, 2}));
    Step(Down | Right);
    Test->TestFalse(TEXT("Holding the direction beyond the edge cannot rerun the just-frame"),
        Buffer.Matches({EMotionType::JustFrame, ENumpadDir::DownForward, 2}));

    FMatchStateSnapshot Mirrored = Start;
    Swap(Mirrored.Fighters[0].Position, Mirrored.Fighters[1].Position);
    Manager->LoadState(Mirrored);
    Step(Left);
    Test->TestTrue(TEXT("Physical left maps to forward after a side switch"),
        Buffer.GetFrame().NumpadDir == ENumpadDir::Forward);
    FMatchStateSnapshot BeforeWrap{};
    Manager->SaveState(BeforeWrap);
    Step(0, 61); Step(Left | LP);
    const uint32 Expected = ComputeSnapshotChecksum(State);
    Test->TestTrue(TEXT("Ring history wraps at 60 and rejects unavailable frames"),
        Buffer.FrameCount == 60 && Buffer.GetFrame(59).RawMask == 0 && Buffer.GetFrame(60).RawMask == 0);
    Manager->LoadState(BeforeWrap);
    Step(0, 61, true); Step(Left | LP, 1, true);
    Test->TestEqual(TEXT("Input history and buffered actions replay identically"), ComputeSnapshotChecksum(State), Expected);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSystem04InputTest, "BackyardBeatdown.System04.Input",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSystem04InputTest::RunTest(const FString& Parameters)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (!TestNotNull(TEXT("Transient PIE map"), World))
    {
        return false;
    }
    World->GetWorldSettings()->DefaultGameMode = ACombatTestGameMode::StaticClass();
    if (!TestNotNull(TEXT("Fighting match manager"), World->SpawnActor<AFightingMatchManager>()))
    {
        return false;
    }
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FVerifySystem04PIE(this, FPlatformTime::Seconds() + 30));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
