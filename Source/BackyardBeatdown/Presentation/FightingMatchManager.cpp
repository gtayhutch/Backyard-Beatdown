#include "FightingMatchManager.h"

#include "FighterInputBridge.h"
#include "FighterFeedbackComponent.h"
#include "../Data/MoveDataAsset.h"
#include "../SimCore/Combat/CombatCollisionSolver.h"
#include "../Data/StageDataAsset.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Math/UnrealMathUtility.h"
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

    const TCHAR* WallImpactName(EWallImpactType Impact)
    {
        switch (Impact)
        {
        case EWallImpactType::FlushWallSplat: return TEXT("FlushWallSplat");
        case EWallImpactType::ObliqueWallSlide: return TEXT("ObliqueWallSlide");
        default: return TEXT("None");
        }
    }
}

AFightingMatchManager::AFightingMatchManager()
{
    PrimaryActorTick.bCanEverTick = true;
    InputBridge = CreateDefaultSubobject<UFighterInputBridge>(TEXT("FighterInputBridge"));
    Feedback = CreateDefaultSubobject<UFighterFeedbackComponent>(TEXT("FighterFeedback"));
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
}

void AFightingMatchManager::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (bEnableDebugKeyboard)
    {
        ReadDebugKeyboard();
    }
    constexpr double MaxFrameTime = 6 * kFixedDeltaSeconds;
    const float PresentationRate = Feedback->ConsumeSimulationRate(DeltaTime);
    Accumulator += bSimulationPaused ? 0.0 : FMath::Clamp(static_cast<double>(DeltaTime), 0.0, MaxFrameTime) * PresentationRate;
    while (Accumulator >= kFixedDeltaSeconds)
    {
        StepSimulation(CurrentInputs, false);
        Accumulator -= kFixedDeltaSeconds;
    }
    RenderAlpha = bSimulationPaused ? 1.0f : static_cast<float>(Accumulator / kFixedDeltaSeconds);
    FlushCombatFeedback();
    if (bDrawSpatialDebug)
    {
        DrawSpatialDebug();
        DrawStageDebug();
        DrawInputDebug();
        DrawCombatDebug();
    }
}

void AFightingMatchManager::ReadDebugKeyboard()
{
    APlayerController* Controller = GetWorld()->GetFirstPlayerController();
    if (!Controller)
    {
        return;
    }
    const auto ReadKey = [Controller](const FKey& Key, EMovementInput Input)
    {
        return Controller->IsInputKeyDown(Key) ? static_cast<uint16>(Input) : uint16{};
    };
    if (bEnableFighterInput && InputBridge->Install(*Controller))
    {
        CurrentInputs = InputBridge->ReadInput();
    }
    else
    {
        CurrentInputs.bScreenRelative = false;
        CurrentInputs.PlayerInput[0] = ReadKey(EKeys::W, EMovementInput::Forward) |
            ReadKey(EKeys::S, EMovementInput::Back) | ReadKey(EKeys::Q, EMovementInput::Left) |
            ReadKey(EKeys::E, EMovementInput::Right) | ReadKey(EKeys::LeftShift, EMovementInput::DashForward) |
            ReadKey(EKeys::LeftAlt, EMovementInput::Backdash) | ReadKey(EKeys::C, EMovementInput::Crouch) |
            ReadKey(EKeys::SpaceBar, EMovementInput::Jump);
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

void AFightingMatchManager::DrawCombatDebug() const
{
    const auto Draw = [this](const FSimCapsule& Capsule, FColor Color)
    {
        const FVector Start = Capsule.Start.ToFVector();
        const FVector End = Capsule.End.ToFVector();
        const FVector Delta = End - Start;
        const float Radius = Capsule.Radius.ToFloat();
        const FQuat Rotation = Delta.IsNearlyZero() ? FQuat::Identity :
            FQuat::FindBetweenNormals(FVector::UpVector, Delta.GetSafeNormal());
        DrawDebugCapsule(GetWorld(), (Start + End) * 0.5, static_cast<float>(Delta.Size() * 0.5) + Radius,
            Radius, Rotation, Color, false, -1.0f, 0, 1.8f);
    };
    for (int32 Index = 0; Index < 2; ++Index)
    {
        const FFighterSimState& Fighter = GetCurrentSnapshot().Fighters[Index];
        const FHurtboxProfile Hurt = FCombatCollisionSolver::GetHurtboxes(Fighter);
        for (int32 Volume = 0; Volume < Hurt.Count; ++Volume)
        {
            Draw(Hurt.Capsules[Volume], FColor::Green);
        }
        if (const FBakedMove* Move = GetBakedMoveset(Index).GetMove(Fighter.ActiveMoveID))
        {
            for (const FHitboxDef& Hitbox : Move->Hitboxes)
            {
                if (Fighter.StateFrame >= Hitbox.ActiveStartFrame && Fighter.StateFrame <= Hitbox.ActiveEndFrame)
                {
                    Draw(FCombatCollisionSolver::ToWorld(Hitbox.LocalCapsule, Fighter), FColor::Red);
                }
            }
        }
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

void AFightingMatchManager::DrawSpatialDebug() const
{
    const FMatchStateSnapshot& Snapshot = GetCurrentSnapshot();
    const FMovementConfig& Config = Simulation.GetMovementConfig();
    for (int32 Index = 0; Index < 2; ++Index)
    {
        const FFighterSimState& Fighter = Snapshot.Fighters[Index];
        const FCombatAxisFrame Axis = FCombatAxisSolver::BuildAxis(Fighter.Position.GetXY(),
            Snapshot.Fighters[1 - Index].Position.GetXY(), Fighter.SavedForwardAxis);
        const FVector Base = Fighter.Position.ToFVector();
        const FVector Top = Base + FVector(0.0, 0.0, Config.PushHeight.ToFloat());
        DrawDebugCylinder(GetWorld(), Base, Top, Config.PushRadius.ToFloat(), 20, FColor::Yellow, false, -1.0f, 0, 1.5f);
        const FVector Facing = FRotator(0.0, Fighter.FacingYaw.ToFloat(), 0.0).Vector();
        const FVector Forward(Axis.ForwardAxis.X.ToFloat(), Axis.ForwardAxis.Y.ToFloat(), 0.0);
        const FVector Right(Axis.RightAxis.X.ToFloat(), Axis.RightAxis.Y.ToFloat(), 0.0);
        const FVector Center = (Base + Top) * 0.5;
        DrawDebugDirectionalArrow(GetWorld(), Top, Top + Facing * 80.0, 12.0f, FColor::Blue, false, -1.0f, 0, 2.0f);
        DrawDebugDirectionalArrow(GetWorld(), Center, Center + Forward * 80.0, 12.0f, FColor::Green, false, -1.0f, 0, 2.0f);
        DrawDebugDirectionalArrow(GetWorld(), Center, Center + Right * 65.0, 12.0f, FColor::Red, false, -1.0f, 0, 2.0f);
    }
}

void AFightingMatchManager::DrawStageDebug() const
{
    const FBakedStage& Stage = GetBakedStage();
    if (Stage.bIsInfiniteStage)
    {
        return;
    }
    const FMatchStateSnapshot& State = GetCurrentSnapshot();
    const double FloorZ = Stage.FloorZ.ToFloat();
    const FVector Height(0.0, 0.0, 250.0);
    for (int32 Index = 0; Index < Stage.WallCount; ++Index)
    {
        const FBakedWallSegment& Wall = Stage.Walls[Index];
        const bool bBroken = (State.BrokenWallMask & (1u << Index)) != 0;
        const FColor Color = bBroken ? FColor::Orange : FColor::Cyan;
        const FVector Start(Wall.Start.X.ToFloat(), Wall.Start.Y.ToFloat(), FloorZ);
        const FVector End(Wall.End.X.ToFloat(), Wall.End.Y.ToFloat(), FloorZ);
        const FVector Mid = (Start + End + Height) * 0.5;
        const FVector Normal(Wall.InwardNormal.X.ToFloat(), Wall.InwardNormal.Y.ToFloat(), 0.0);
        DrawDebugLine(GetWorld(), Start, End, Color, false, -1.0f, 0, 2.0f);
        DrawDebugLine(GetWorld(), Start + Height, End + Height, Color, false, -1.0f, 0, 2.0f);
        DrawDebugLine(GetWorld(), Start, Start + Height, Color, false, -1.0f, 0, 2.0f);
        DrawDebugDirectionalArrow(GetWorld(), Mid, Mid + Normal * 65.0, 12.0f, FColor::White, false, -1.0f, 0, 2.0f);
    }

    if (GEngine)
    {
        const uint64 MessageKey = GetUniqueID();
        const FFighterSimState& Fighter = State.Fighters[0];
        const FFixedVec2 Position = Fighter.Position.GetXY();
        const FFixedVec2 Facing{FFixedTrig::Cos(Fighter.FacingYaw), FFixedTrig::Sin(Fighter.FacingYaw)};
        const auto Query = [&Stage, &State, &Position, this](const FFixedVec2& Direction)
        {
            return FStageCollisionSolver::QueryWallProximity(Stage, Position, Direction,
                Simulation.GetMovementConfig().PushRadius, State.BrokenWallMask);
        };
        const FWallProximityResult Wall = Query(Facing);
        if (!Wall.bNearWall)
        {
            GEngine->AddOnScreenDebugMessage(MessageKey, 0.1f, FColor::White,
                TEXT("Approach a wall to inspect impact angles.  R Save  |  B Break wall 0  |  T Restore"));
            return;
        }
        const FFixedVec2 IntoWall = -Wall.WallInwardNormal;
        const EWallImpactType Flush = Query(IntoWall).ImpactType;
        const EWallImpactType Glance = Query(IntoWall.RotateByDegrees(FFixed32::FromInt(60))).ImpactType;
        const EWallImpactType Away = Query(-IntoWall).ImpactType;
        GEngine->AddOnScreenDebugMessage(MessageKey, 0.1f, FColor::White, FString::Printf(
            TEXT("Wall %d / %.1f cm | Facing: %s | Head-on: %s | 60 degrees: %s | Away: %s"),
            Wall.SegmentIndex, Wall.DistanceToWall.ToFloat(), WallImpactName(Wall.ImpactType),
            WallImpactName(Flush), WallImpactName(Glance), WallImpactName(Away)));
    }
}

void AFightingMatchManager::StepSimulation(const FFrameInputPair& Inputs, bool bIsResimulating)
{
    Simulation.SaveState(PreviousSnapshot);
    Simulation.StepSimulation(Inputs, bIsResimulating, bTestMotion);
    if (!bTestMotion)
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

void AFightingMatchManager::StepPausedFrame()
{
    if (!bSimulationPaused)
    {
        return;
    }
    if (bEnableDebugKeyboard)
    {
        ReadDebugKeyboard();
    }
    StepSimulation(CurrentInputs, false);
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
