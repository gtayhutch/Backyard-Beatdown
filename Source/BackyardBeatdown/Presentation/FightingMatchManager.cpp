#include "FightingMatchManager.h"

#include "FighterInputBridge.h"
#include "FighterFeedbackComponent.h"
#include "SimDebugRenderer.h"
#include "../Data/MoveDataAsset.h"
#include "../SimCore/Combat/CombatCollisionSolver.h"
#include "../Data/StageDataAsset.h"
#include "../UI/CombatHUDWidget.h"
#include "../UI/TrainingModeManager.h"
#include "../UI/TrainingOverlayWidget.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Math/UnrealMathUtility.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Templates/UnrealTemplate.h"

DEFINE_LOG_CATEGORY_STATIC(LogFightingSimulation, Log, All);

namespace
{
    FAutoConsoleCommandWithWorld PauseSimulation(TEXT("Sim.Pause"), TEXT("Toggle pause on the fighting simulation."),
        FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
        {
            if (World)
            {
                for (TActorIterator<AFightingMatchManager> Match(World); Match; ++Match)
                {
                    Match->SetSimulationPaused(!Match->IsSimulationPaused());
                }
            }
        }));
    FAutoConsoleCommandWithWorld StepSimulationFrame(TEXT("Sim.StepOneFrame"), TEXT("Step a paused fighting simulation once."),
        FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
        {
            if (World)
            {
                for (TActorIterator<AFightingMatchManager> Match(World); Match; ++Match)
                {
                    Match->StepPausedFrame();
                }
            }
        }));
    FAutoConsoleCommandWithWorldAndArgs SetTimer(TEXT("Sim.SetTimer"), TEXT("Set the round timer in seconds."),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            int32 Seconds = 0;
            if (World && Args.Num() == 1 && LexTryParseString(Seconds, *Args[0]))
            {
                for (TActorIterator<AFightingMatchManager> Match(World); Match; ++Match)
                {
                    Match->SetRoundTimer(FMath::Clamp(Seconds, 0, 60) * kSimTickRate);
                }
            }
        }));
    template<class Callback>
    void ForEveryMatch(UWorld* World, Callback Apply)
    {
        if (World)
        {
            for (TActorIterator<AFightingMatchManager> Match(World); Match; ++Match)
            {
                if (!Match->IsRollbackPeer())
                {
                    Apply(**Match);
                }
            }
        }
    }

    FAutoConsoleCommandWithWorldAndArgs DebugBoxes(TEXT("Sim.DebugBoxes"), TEXT("Set combat wireframes to 0 or 1."),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            if (Args.Num() == 1)
            {
                ForEveryMatch(World, [&Args](AFightingMatchManager& Match) { Match.SetDebugBoxes(Args[0] == TEXT("1")); });
            }
        }));
    FAutoConsoleCommandWithWorldAndArgs Training(TEXT("Sim.Training"), TEXT("Set training mode to 0 or 1."),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            if (Args.Num() == 1)
            {
                ForEveryMatch(World, [&Args](AFightingMatchManager& Match) { Match.SetTrainingMode(Args[0] == TEXT("1")); });
            }
        }));
    FAutoConsoleCommandWithWorldAndArgs DummyMode(TEXT("Sim.Dummy"), TEXT("Set dummy: 0 Stand, 1 Crouch, 2 GuardAll, 3 GuardAfterFirstHit, 4/5 Sidestep, 6/7 Tech Roll."),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            int32 Mode = -1;
            if (Args.Num() == 1 && LexTryParseString(Mode, *Args[0]) && Mode >= 0 &&
                Mode <= static_cast<int32>(EDummyBehavior::WakeupTechRollRight))
            {
                ForEveryMatch(World, [Mode](AFightingMatchManager& Match) { Match.GetTrainingMode()->SetDummyBehavior(static_cast<EDummyBehavior>(Mode)); });
            }
        }));
    FAutoConsoleCommandWithWorldAndArgs NetStats(TEXT("Sim.NetStats"), TEXT("Set the loopback network overlay to 0 or 1."),
        FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
        {
            if (Args.Num() == 1)
            {
                ForEveryMatch(World, [&Args](AFightingMatchManager& Match) { Match.SetNetworkStats(Args[0] == TEXT("1")); });
            }
        }));
    FAutoConsoleCommandWithWorld RollbackStress(TEXT("Sim.RunRollbackStressTest"), TEXT("Verify 3000 confirmed frames across two simulated network peers."),
        FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
        {
            ForEveryMatch(World, [](AFightingMatchManager& Match)
            {
                FRollbackPlaytest::RunStressTest(Match, 3000);
            });
        }));
    FFrameInputPair MakeTestInputs(int32 Frame)
    {
        return {{static_cast<uint16>((Frame / 7) & 1), static_cast<uint16>((Frame / 11 + 1) & 1)}};
    }

    bool CheckFixedMath()
    {
        const FFixed32 One = FFixed32::FromInt(1);
        const FFixed32 Zero{};
        const FFixed32 Large = FFixed32::FromInt(50000);
        constexpr int32 MinRaw = std::numeric_limits<int32>::min();
        constexpr int32 MaxRaw = std::numeric_limits<int32>::max();
        const FFixed32 AngleError = FFixed32::Abs(FFixedTrig::Atan2(One, One) - FFixed32::FromInt(45));
        const FFixedVec2 East{One, Zero};
        const FFixedVec2 North{Zero, One};
        const FFixedVec2 Small{FFixed32::FromRaw(1), FFixed32::FromRaw(1)};
        const FFixedVec3 LargeVector{FFixed32::FromRaw(MinRaw), FFixed32::FromRaw(MinRaw), FFixed32::FromRaw(MinRaw)};
        const FFixedVec3 Normal = LargeVector.GetNormalizedSafe();
        return FFixed32::Sqrt(FFixed32::FromInt(2)).GetRawValue() == 1414 &&
            FFixedTrig::Sin(FFixed32::FromInt(90)) == One &&
            FFixedTrig::Cos(FFixed32::FromInt(180)) == -One &&
            FFixedTrig::Atan2(Zero, -One) == FFixed32::FromInt(-180) &&
            AngleError.GetRawValue() <= 100 &&
            (Large * Large).GetRawValue() == MaxRaw &&
            (Large * -Large).GetRawValue() == MinRaw &&
            One / Zero == Zero &&
            East.RotateByDegrees(FFixed32::FromInt(90)) == North &&
            East.Cross2D(North) == One &&
            Small.GetNormalizedSafe() == FFixedVec2{FFixed32::FromRaw(707), FFixed32::FromRaw(707)} &&
            LargeVector.LengthSquared64() == std::numeric_limits<int64>::max() &&
            Normal.X.GetRawValue() == -577 && Normal.X == Normal.Y && Normal.Y == Normal.Z;
    }

}

AFightingMatchManager::AFightingMatchManager()
{
    PrimaryActorTick.bCanEverTick = true;
    InputBridge = CreateDefaultSubobject<UFighterInputBridge>(TEXT("FighterInputBridge"));
    Feedback = CreateDefaultSubobject<UFighterFeedbackComponent>(TEXT("FighterFeedback"));
    TrainingMode = CreateDefaultSubobject<UTrainingModeManager>(TEXT("TrainingMode"));
    DebugRenderer = CreateDefaultSubobject<USimDebugRenderer>(TEXT("SimDebugRenderer"));
    Simulation.SaveState(PreviousSnapshot);
}

void AFightingMatchManager::BeginPlay()
{
    Super::BeginPlay();
    if (StageDataAsset)
    {
        FBakedStage BakedStage;
        if (StageDataAsset->Bake(BakedStage))
        {
            Simulation.InitializeStage(BakedStage);
            Simulation.SaveState(PreviousSnapshot);
        }
    }
    const UFighterMovesetDataAsset* Assets[2] = {FighterOneMoveset, FighterTwoMoveset};
    for (int32 Index = 0; Index < 2; ++Index)
    {
        FBakedMoveset Baked;
        if (BakeMoveset(Assets[Index], Baked))
        {
            Simulation.InitializeMoveset(Index, MoveTemp(Baked));
        }
    }
    if (bRunStartupSelfTest)
    {
        RunSystem01DeterminismTest();
    }
    if (Feedback)
    {
        PresentedHandle = Feedback->OnPresented.AddUObject(this, &AFightingMatchManager::HandlePresentedEvent);
    }
    if (!bIsRollbackPeer)
    {
        bIsTrainingMode |= bEnableMatchFlow && FParse::Param(FCommandLine::Get(), TEXT("BackyardTraining"));
    }
    if (bEnableMatchFlow || bIsTrainingMode)
    {
        Simulation.EnableMatchFlow(bIsTrainingMode);
        Simulation.SaveState(PreviousSnapshot);
    }
    ++VisualResetSerial;
    if (bIsRollbackPeer)
    {
        SetActorTickEnabled(false);
    }
    else if (bEnableMatchFlow && !bIsTrainingMode && FParse::Param(FCommandLine::Get(), TEXT("BackyardRollback")))
    {
        StartRollbackPlaytest();
        bShowNetworkStats = true;
    }
}

void AFightingMatchManager::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (Feedback && PresentedHandle.IsValid())
    {
        Feedback->OnPresented.Remove(PresentedHandle);
        PresentedHandle.Reset();
    }
    RollbackPlaytest.Reset();
    if (RollbackPeer.IsValid() && EndPlayReason == EEndPlayReason::Destroyed)
    {
        RollbackPeer->Destroy();
    }
    if (CombatHUD)
    {
        CombatHUD->RemoveFromParent();
    }
    if (TrainingOverlay)
    {
        TrainingOverlay->RemoveFromParent();
    }
    Super::EndPlay(EndPlayReason);
}

void AFightingMatchManager::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    ReadPlayerInput();
    if (bEnableDebugKeyboard)
    {
        ReadDebugKeyboard();
    }
    constexpr double MaxFrameTime = 6 * kFixedDeltaSeconds;
    const double ClampedDelta = FMath::Clamp(static_cast<double>(DeltaTime), 0.0, MaxFrameTime);
    const float PresentationRate = (bSimulationPaused || IsRollbackActive()) ? 1.0f : Feedback->ConsumeSimulationRate(static_cast<float>(ClampedDelta));
    Accumulator += bSimulationPaused ? 0.0 : ClampedDelta * PresentationRate;
    while (Accumulator >= kFixedDeltaSeconds)
    {
        StepLocalFrame(CurrentInputs);
        Accumulator -= kFixedDeltaSeconds;
    }
    RenderAlpha = bSimulationPaused ? 1.0f : static_cast<float>(Accumulator / kFixedDeltaSeconds);
    FlushCombatFeedback();
    UpdateWidgets();
    if (bShowNetworkStats && RollbackPlaytest && GEngine)
    {
        const FString Status = RollbackPlaytest->GetNetworkStats();
        GEngine->AddOnScreenDebugMessage(uint64{GetUniqueID()} << 5, 0.15f,
            Status.EndsWith(TEXT("DESYNC")) ? FColor::Red : Status.EndsWith(TEXT("SYNCED")) ? FColor::Green : FColor::White, Status);
    }
    if (bDrawSpatialDebug)
    {
        DebugRenderer->Draw(*this);
        if (!bIsTrainingMode)
        {
            DrawInputDebug();
        }
    }
}

void AFightingMatchManager::UpdateWidgets()
{
    if (!GetCurrentSnapshot().MatchFlow.bEnabled || !FApp::CanEverRender())
    {
        return;
    }
    APlayerController* Controller = GetWorld()->GetFirstPlayerController();
    if (!Controller || !Controller->GetLocalPlayer())
    {
        return;
    }
    if (!CombatHUD)
    {
        CombatHUD = CreateWidget<UCombatHUDWidget>(Controller, CombatHUDClass ? CombatHUDClass.Get() : UCombatHUDWidget::StaticClass());
        if (CombatHUD)
        {
            CombatHUD->SetVisibility(ESlateVisibility::HitTestInvisible);
            CombatHUD->AddToViewport();
        }
    }
    if (CombatHUD)
    {
        const FMatchStateSnapshot& Snapshot = GetCurrentSnapshot();
        CombatHUD->UpdateFromViewModel(FHUDViewModel::FromSnapshot(Snapshot));
        if (LastHUDResetSerial != VisualResetSerial)
        {
            LastHUDResetSerial = VisualResetSerial;
            bLastHUDRage[0] = Snapshot.Fighters[0].bInRage;
            bLastHUDRage[1] = Snapshot.Fighters[1].bInRage;
        }
        const FMatchStateSnapshot* RageSnapshot = RollbackPlaytest ? RollbackPlaytest->GetConfirmedSnapshot() : &Snapshot;
        if (RageSnapshot && !bTestMotion)
        {
            for (int32 Side = 0; Side < 2; ++Side)
            {
                const bool bInRage = RageSnapshot->Fighters[Side].bInRage;
                if (bInRage && !bLastHUDRage[Side])
                {
                    CombatHUD->ShowCalloutBanner(Side, FText::FromString(TEXT("RAGE")));
                }
                bLastHUDRage[Side] = bInRage;
            }
        }
    }
    if (bIsTrainingMode && !TrainingOverlay)
    {
        TrainingOverlay = CreateWidget<UTrainingOverlayWidget>(Controller,
            TrainingOverlayClass ? TrainingOverlayClass.Get() : UTrainingOverlayWidget::StaticClass());
        if (TrainingOverlay)
        {
            TrainingOverlay->SetVisibility(ESlateVisibility::HitTestInvisible);
            TrainingOverlay->AddToViewport(1);
        }
    }
    if (TrainingOverlay)
    {
        TrainingOverlay->SetTrainingStatus(TrainingMode->GetStatus());
    }
}

void AFightingMatchManager::ReadPlayerInput()
{
    APlayerController* Controller = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
    if (!Controller)
    {
        return;
    }
    if (bEnableFighterInput && !bDebugInputOverride && InputBridge->Install(*Controller))
    {
        CurrentInputs = InputBridge->ReadInput();
        if (bEnableMatchFlow || bIsTrainingMode)
        {
            CurrentInputs.PlayerInput[0] |= Controller->IsInputKeyDown(EKeys::L) ? InputBit(EInputBit::Rage) : 0;
            CurrentInputs.PlayerInput[1] |= Controller->IsInputKeyDown(EKeys::NumPadThree) ? InputBit(EInputBit::Rage) : 0;
            if (GetCurrentSnapshot().MatchFlow.Phase == EMatchPhase::MatchOver && Controller->WasInputKeyJustPressed(EKeys::Enter))
            {
                if (RollbackPeer.IsValid())
                {
                    RollbackPlaytest.Reset();
                    RollbackPeer->Destroy();
                    StartRollbackPlaytest();
                }
                else
                {
                    RestartMatch();
                }
            }
        }
    }
    if (Controller->WasInputKeyJustPressed(EKeys::F1))
    {
        SetDebugBoxes(!bDrawSpatialDebug);
    }
    if (bIsTrainingMode)
    {
        TrainingMode->ReadControls(*Controller);
    }
}

void AFightingMatchManager::ReadDebugKeyboard()
{
    APlayerController* Controller = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
    if (!Controller)
    {
        return;
    }
    if (!bEnableFighterInput && !bDebugInputOverride)
    {
        const auto ReadKey = [Controller](const FKey& Key, EMovementInput Input)
        {
            return Controller->IsInputKeyDown(Key) ? static_cast<uint16>(Input) : uint16{};
        };
        CurrentInputs.bScreenRelative = false;
        CurrentInputs.PlayerInput[0] = ReadKey(EKeys::W, EMovementInput::Forward) |
            ReadKey(EKeys::S, EMovementInput::Back) | ReadKey(EKeys::Q, EMovementInput::Left) |
            ReadKey(EKeys::E, EMovementInput::Right) | ReadKey(EKeys::LeftShift, EMovementInput::DashForward) |
            ReadKey(EKeys::LeftAlt, EMovementInput::Backdash) | ReadKey(EKeys::C, EMovementInput::Crouch) |
            ReadKey(EKeys::SpaceBar, EMovementInput::Jump);
    }
    if (IsRollbackActive())
    {
        return;
    }

    constexpr uint8 Save = 1 << 0;
    constexpr uint8 Break = 1 << 1;
    constexpr uint8 Restore = 1 << 2;
    constexpr uint8 SwapSides = 1 << 3;
    const uint8 StageDebugKeys = (Controller->IsInputKeyDown(EKeys::R) ? Save : 0) |
        (Controller->IsInputKeyDown(EKeys::B) ? Break : 0) |
        (Controller->IsInputKeyDown(EKeys::T) ? Restore : 0) |
        (Controller->IsInputKeyDown(EKeys::X) ? SwapSides : 0);
    const uint8 Pressed = StageDebugKeys & ~PreviousStageDebugKeys;
    PreviousStageDebugKeys = StageDebugKeys;
    if (Pressed & Save)
    {
        SaveState(DebugSavedState);
        bHasDebugSavedState = true;
    }
    if (Pressed & Break)
    {
        Simulation.TryTriggerWallBreak(0);
    }
    if ((Pressed & Restore) && bHasDebugSavedState)
    {
        LoadState(DebugSavedState);
    }
    if (Pressed & SwapSides)
    {
        FMatchStateSnapshot Swapped{};
        SaveState(Swapped);
        Swap(Swapped.Fighters[0].Position, Swapped.Fighters[1].Position);
        LoadState(Swapped);
    }
}

void AFightingMatchManager::DrawInputDebug()
{
    if (!GEngine || !CurrentInputs.bScreenRelative)
    {
        return;
    }
    const FMatchStateSnapshot& Snapshot = GetCurrentSnapshot();
    const FInputRingBuffer& Buffer = Snapshot.Fighters[0].InputBuffer;
    const FSimInputFrame& Frame = Buffer.GetFrame();
    const auto ButtonsText = [](uint8 Buttons)
    {
        FString Text;
        for (int32 Button = 0; Button < 4; ++Button)
        {
            if (Buttons & (1u << Button))
            {
                if (!Text.IsEmpty())
                {
                    Text += TEXT("+");
                }
                Text.AppendInt(Button + 1);
            }
        }
        return Text;
    };
    FString History;
    int32 Age = 0;
    for (int32 Entry = 0; Entry < 10 && Age < Buffer.FrameCount; ++Entry)
    {
        const FSimInputFrame& Start = Buffer.GetFrame(Age);
        int32 Hold = 1;
        while (Age + Hold < Buffer.FrameCount && Buffer.GetFrame(Age + Hold).RawMask == Start.RawMask &&
            Buffer.GetFrame(Age + Hold).NumpadDir == Start.NumpadDir)
        {
            ++Hold;
        }
        History += FString::Printf(TEXT("  %d%s[%df]"), static_cast<int32>(Start.NumpadDir), *ButtonsText(Start.HeldButtons), Hold);
        Age += Hold;
    }
    const uint64 Key = uint64{GetUniqueID()} << 3;
    const FFighterSimState& Fighter = Snapshot.Fighters[0];
    GEngine->AddOnScreenDebugMessage(Key + 4, 0.1f, FColor::Yellow,
        FString::Printf(TEXT("State %s  |  Frame %d  |  Move %d  |  Queued %d  |  WS %d  |  BT %s"),
            *StaticEnum<EFighterState>()->GetNameStringByValue(static_cast<int64>(Fighter.CurrentState)),
            Fighter.StateFrame, Fighter.ActiveMoveID, Fighter.QueuedStringMoveID, Fighter.WhileStandingTimer,
            Fighter.bIsBackturned ? TEXT("yes") : TEXT("no")));
    const FFighterSimState& Opponent = Snapshot.Fighters[1];
    GEngine->AddOnScreenDebugMessage(Key + 5, 0.1f, FColor::White,
        FString::Printf(TEXT("P1 HP %d + %d gray   |   P2 HP %d + %d gray   |   P2 combo %d (%d damage)"),
            Fighter.Health, Fighter.RecoverableHealth, Opponent.Health, Opponent.RecoverableHealth,
            Opponent.ComboState.HitCount, Opponent.ComboState.TotalComboDamage));
    if (Snapshot.ThrowLock.bActive)
    {
        const FThrowLockState& Lock = Snapshot.ThrowLock;
        GEngine->AddOnScreenDebugMessage(Key + 6, 0.1f, FColor::Cyan,
            FString::Printf(TEXT("Throw %d | frame %d | break through %d%s"), Lock.ThrowID, Lock.LockFrame,
                Lock.EffectiveBreakWindow, Lock.bBreakFailed ? TEXT(" | failed attempt") : TEXT("")));
    }
    if (IsGrounded(Opponent.CurrentState) || Opponent.ActiveWakeupOption != EWakeupOption::None)
    {
        GEngine->AddOnScreenDebugMessage(Key + 7, 0.1f, FColor::Cyan,
            FString::Printf(TEXT("P2 ground %s | wakeup %s | recovery %df | invulnerable %s"),
                *StaticEnum<EGroundedOrientation>()->GetNameStringByValue(static_cast<int64>(Opponent.GroundOrientation)),
                *StaticEnum<EWakeupOption>()->GetNameStringByValue(static_cast<int64>(Opponent.ActiveWakeupOption)),
                Opponent.GroundImpactTimer, Opponent.bIsInvulnerableToStrikes ? TEXT("yes") : TEXT("no")));
    }
    GEngine->AddOnScreenDebugMessage(Key + 1, 0.1f, FColor::Green, FString::Printf(TEXT("P1 %d %s  |  History %s"),
        static_cast<int32>(Frame.NumpadDir), *ButtonsText(Frame.HeldButtons), *History));
    if (Snapshot.SimFrame == LastInputDebugFrame)
    {
        return;
    }
    LastInputDebugFrame = Snapshot.SimFrame;
    const TCHAR* Detected = nullptr;
    if (Buffer.LastCombinedButtons == 3)
    {
        Detected = TEXT("1+2 (COMBINED)");
    }
    if (Frame.NumpadDir != Buffer.GetFrame(1).NumpadDir)
    {
        if (Buffer.Matches({EMotionType::CrouchDash})) { Detected = TEXT("CROUCH DASH (6,5,2,3)"); }
        else if (Buffer.Matches({EMotionType::QCF})) { Detected = TEXT("QCF (236)"); }
        else if (Buffer.Matches({EMotionType::QCB})) { Detected = TEXT("QCB (214)"); }
        else if (Buffer.Matches({EMotionType::DoubleTapForward})) { Detected = TEXT("f,f"); }
        else if (Buffer.Matches({EMotionType::DoubleTapBack})) { Detected = TEXT("b,b"); }
    }
    if (Detected)
    {
        GEngine->AddOnScreenDebugMessage(Key + 2, 1.2f, FColor::Cyan, FString::Printf(TEXT("DETECTED: %s"), Detected));
    }
    if (Buffer.Matches({EMotionType::JustFrame, Frame.NumpadDir, Frame.NewlyPressedButtons}))
    {
        GEngine->AddOnScreenDebugMessage(Key + 3, 1.2f, FColor::Cyan, TEXT("DETECTED: JUST FRAME!"));
    }
}

void AFightingMatchManager::StepSimulation(const FFrameInputPair& Inputs, bool bIsResimulating)
{
    Simulation.SaveState(PreviousSnapshot);
    Simulation.StepSimulation(Inputs, bIsResimulating, bTestMotion);
    if (RollbackPlaytest && !bTestMotion)
    {
        RollbackPlaytest->CaptureFeedback(*this, PreviousSnapshot);
    }
    else if (!bTestMotion && !bIsRollbackPeer)
    {
        PresentationBus.RecordFrame(*this, PreviousSnapshot, bIsResimulating);
    }
    if (bDrawSpatialDebug && !bIsResimulating && GEngine)
    {
        const FResolvedFrameHits& Hits = GetResolvedHits();
        for (int32 Index = 0; Index < Hits.Count; ++Index)
        {
            const FResolvedHitResult& Result = Hits.Hits[Index];
            const FHitEvent& Hit = Result.Hit;
            const TCHAR* Label = Result.Outcome == EHitOutcome::Blocked ? TEXT("Block") :
                Result.Outcome == EHitOutcome::CounterHit ? TEXT("Counter hit") :
                Result.Outcome == EHitOutcome::PowerCrushAbsorbed ? TEXT("Armor") : TEXT("Hit");
            GEngine->AddOnScreenDebugMessage(INDEX_NONE, 1.25f, FColor::Red,
                FString::Printf(TEXT("P%d %s P%d | move %d | %d damage (%d%%)%s%s%s"), Hit.AttackerIndex + 1, Label,
                    Hit.DefenderIndex + 1, Hit.MoveID, Result.Damage, Result.ScalePercent,
                    Hit.bIsSimultaneousTrade ? TEXT(" | trade") : TEXT(""), Result.bTornado ? TEXT(" | Tornado") : TEXT(""),
                    Result.bWallSplat ? TEXT(" | Wall splat") : TEXT("")));
        }
    }
}

void AFightingMatchManager::RestartMatch()
{
    Simulation.EnableMatchFlow(bIsTrainingMode);
    FMatchStateSnapshot Reset;
    Simulation.SaveState(Reset);
    ++VisualResetSerial;
    PreviousSnapshot = Reset;
    PresentationBus.Reset();
    Feedback->ResetPresentation();
}

void AFightingMatchManager::SetTrainingMode(bool bEnabled)
{
    if (IsRollbackActive())
    {
        return;
    }
    bIsTrainingMode = bEnabled;
    if (!bEnabled && TrainingOverlay)
    {
        TrainingOverlay->RemoveFromParent();
        TrainingOverlay = nullptr;
    }
    RestartMatch();
    if (bEnabled)
    {
        TrainingMode->ResetPositions(0);
    }
}

void AFightingMatchManager::StepLocalFrame(const FFrameInputPair& Inputs)
{
    if (RollbackPlaytest)
    {
        RollbackPlaytest->Tick(Inputs);
        return;
    }
    if (!bIsTrainingMode)
    {
        StepSimulation(Inputs, false);
        return;
    }
    const bool bNeutralGuard = TrainingMode->AllowsNeutralGuard();
    const FFrameInputPair Routed = TrainingMode->RouteInputs(Inputs);
    Simulation.SetTrainingNeutralGuard(bNeutralGuard || TrainingMode->AllowsNeutralGuard());
    StepSimulation(Routed, false);
    TrainingMode->ObserveFrame(GetResolvedHits());
    if (TrainingOverlay)
    {
        TrainingOverlay->CaptureFrame(GetCurrentSnapshot(), GetResolvedHits(), GetBakedMoveset(0), GetBakedMoveset(1));
    }
}

bool AFightingMatchManager::StartRollbackPlaytest()
{
    if (bIsTrainingMode || bIsRollbackPeer || IsRollbackActive())
    {
        return false;
    }
    AFightingMatchManager* Peer = FRollbackPlaytest::SpawnPeer(*this);
    if (!Peer)
    {
        return false;
    }
    LoadState(Peer->GetCurrentSnapshot());
    RollbackPeer = Peer;
    RollbackPlaytest = MakeUnique<FRollbackPlaytest>(*this, *Peer);
    return true;
}

void AFightingMatchManager::LoadRollbackState(const FMatchStateSnapshot& InSnapshot)
{
    Simulation.LoadState(InSnapshot);
    PreviousSnapshot = InSnapshot;
}

void AFightingMatchManager::SaveState(FMatchStateSnapshot& OutSnapshot) const
{
    Simulation.SaveState(OutSnapshot);
}

void AFightingMatchManager::LoadState(const FMatchStateSnapshot& InSnapshot)
{
    Simulation.LoadState(InSnapshot);
    ++VisualResetSerial;
    PresentationBus.Reset();
    Feedback->ResetPresentation();
    if (TrainingOverlay)
    {
        TrainingOverlay->ResetHistory();
    }
    PreviousSnapshot = InSnapshot;
    Accumulator = 0;
    RenderAlpha = 0;
}

void AFightingMatchManager::FlushCombatFeedback()
{
    PresentationBus.Flush(*Feedback);
    Feedback->TickPresentation(GetCurrentSnapshot());
}

const UFighterMovesetDataAsset* AFightingMatchManager::GetMovesetAsset(int32 FighterIndex) const
{
    return FighterIndex == 0 ? FighterOneMoveset.Get() : FighterIndex == 1 ? FighterTwoMoveset.Get() : nullptr;
}

void AFightingMatchManager::SetSimulationPaused(bool bPause)
{
    bSimulationPaused = bPause;
    Accumulator = 0.0;
    RenderAlpha = bPause ? 1.0f : 0.0f;
    if (!bPause)
    {
        PreviousSnapshot = GetCurrentSnapshot();
    }
}

void AFightingMatchManager::HandlePresentedEvent(const FHitPresentationEvent& Event)
{
    if (!CombatHUD || bTestMotion)
    {
        return;
    }
    if (Event.Type == EHitPresentationType::WallSplat)
    {
        CombatHUD->ShowCalloutBanner(Event.AttackerIndex, FText::FromString(TEXT("WALL SPLAT")));
    }
    else if (Event.Type == EHitPresentationType::CounterHit)
    {
        CombatHUD->ShowCalloutBanner(Event.AttackerIndex, FText::FromString(TEXT("COUNTER HIT")));
    }
}

void AFightingMatchManager::StepPausedFrame()
{
    if (!bSimulationPaused)
    {
        return;
    }
    ReadPlayerInput();
    if (bEnableDebugKeyboard)
    {
        ReadDebugKeyboard();
    }
    StepLocalFrame(CurrentInputs);
    Accumulator = 0.0;
    RenderAlpha = 1.0f;
}

bool AFightingMatchManager::RunSystem01DeterminismTest()
{
    const TGuardValue<FFightingSimulation> RestoreSimulation(Simulation, FFightingSimulation{});
    const TGuardValue<FMatchStateSnapshot> RestorePrevious(PreviousSnapshot, GetCurrentSnapshot());
    const TGuardValue<double> RestoreAccumulator(Accumulator, 0.0);
    const TGuardValue<float> RestoreAlpha(RenderAlpha, 0.0f);
    const TGuardValue<bool> RestoreMotion(bTestMotion, true);

    for (int32 Frame = 1; Frame <= 300; ++Frame)
    {
        StepSimulation(MakeTestInputs(Frame), false);
    }
    FMatchStateSnapshot At300{};
    SaveState(At300);
    const uint32 Hash300 = ComputeSnapshotChecksum(At300);
    for (int32 Frame = 301; Frame <= 600; ++Frame)
    {
        StepSimulation(MakeTestInputs(Frame), false);
    }
    FMatchStateSnapshot At600{};
    SaveState(At600);
    const uint32 Hash600 = ComputeSnapshotChecksum(At600);

    LoadState(At300);
    const bool bRestored = ComputeSnapshotChecksum(GetCurrentSnapshot()) == Hash300;
    for (int32 Frame = 301; Frame <= 600; ++Frame)
    {
        StepSimulation(MakeTestInputs(Frame), true);
    }
    const uint32 ReplayHash = ComputeSnapshotChecksum(GetCurrentSnapshot());
    const bool bMathPassed = CheckFixedMath();
    const bool bAdvanced = At300.SimFrame == 300 && At600.SimFrame == 600 &&
        At600.MatchTimerFrames == 3000 && At300.Fighters[0].Position != At600.Fighters[0].Position;
    if (!bMathPassed || !bRestored || !bAdvanced || ReplayHash != Hash600 ||
        FMemory::Memcmp(&At600, &GetCurrentSnapshot(), sizeof(At600)) != 0)
    {
        UE_LOG(LogFightingSimulation, Error, TEXT("[FAIL] System 01 Determinism Test. Math=%d Restore=%d Advance=%d Expected=0x%08X Replay=0x%08X"),
            bMathPassed, bRestored, bAdvanced, Hash600, ReplayHash);
        return false;
    }
    UE_LOG(LogFightingSimulation, Display, TEXT("[PASS] System 01 Determinism Test: Hash 0x%08X matched identically after LoadState + 300-frame resimulation."),
        Hash600);
    return true;
}
