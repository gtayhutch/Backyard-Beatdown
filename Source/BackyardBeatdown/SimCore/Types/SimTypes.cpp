#include "SimTypes.h"
#include "../Combat/FighterStateMachine.h"
#include "../Combat/CombatCollisionSolver.h"
#include "../Combat/ThrowSolver.h"
#include "../Combat/GroundStateSolver.h"
#include "../Combat/HitstopManager.h"

namespace
{
    uint16 ReadMovementInput(const FFighterSimState& Fighter, bool bIsOnLeftSide)
    {
        const FInputRingBuffer& Input = Fighter.InputBuffer;
        const auto Bit = [](EMovementInput Movement) { return static_cast<uint16>(Movement); };
        const ENumpadDir Dir = Input.GetFrame().NumpadDir;
        const uint8 Num = static_cast<uint8>(Dir);
        const bool bDirectionChanged = Dir != Input.GetFrame(1).NumpadDir;
        const bool bStepUp = Input.TapDirection(ENumpadDir::Up) ||
            (Dir == ENumpadDir::Up && (Input.GetDirectionHoldFrames() >= 7 || Input.DoubleTapDirection(Dir)));
        const bool bAlreadyStepping = Fighter.SpatialMove == ESpatialMove::Sidestep || Fighter.SpatialMove == ESpatialMove::Sidewalk;
        const bool bHoldingCurrentStepDir =
            (Dir == ENumpadDir::Up && ((Fighter.OrbitSign > 0) == bIsOnLeftSide)) ||
            (Dir == ENumpadDir::Down && ((Fighter.OrbitSign < 0) == bIsOnLeftSide));
        const bool bKeepStepping = bAlreadyStepping && !bDirectionChanged && bHoldingCurrentStepDir;
        const bool bStepDown = (Dir == ENumpadDir::Neutral && Input.TapDirection(ENumpadDir::Down)) ||
            (Dir == ENumpadDir::Down && Input.DoubleTapDirection(Dir));
        uint16 Result = 0;
        if (bKeepStepping)
        {
            Result |= Bit(Fighter.OrbitSign > 0 ? EMovementInput::Right : EMovementInput::Left);
        }
        else if (bStepUp || bStepDown)
        {
            Result |= Bit(bStepUp == bIsOnLeftSide ? EMovementInput::Right : EMovementInput::Left);
        }
        else if (Num <= 3)
        {
            Result |= Bit(EMovementInput::Crouch);
        }
        if (Dir == ENumpadDir::Forward)
        {
            Result |= Bit(EMovementInput::Forward);
            if (bDirectionChanged && Input.Matches({EMotionType::DoubleTapForward}))
            {
                Result |= Bit(EMovementInput::DashForward);
            }
        }
        if (Dir == ENumpadDir::Back)
        {
            Result |= Bit(EMovementInput::Back);
            if (bDirectionChanged && Input.Matches({EMotionType::DoubleTapBack}))
            {
                Result |= Bit(EMovementInput::Backdash);
            }
        }
        return Result;
    }
}

uint32 ComputeSnapshotChecksum(const FMatchStateSnapshot& Snapshot)
{
    uint32 Hash = 2166136261u;
    const uint8* Bytes = reinterpret_cast<const uint8*>(&Snapshot);
    for (SIZE_T I = 0; I < sizeof(Snapshot); ++I)
    {
        Hash ^= Bytes[I];
        Hash *= 16777619u;
    }
    return Hash;
}

FFightingSimulation::FFightingSimulation()
{
    InitializeStage(FBakedStage{});
}

void FFightingSimulation::InitializeStage(const FBakedStage& InStage)
{
    Stage = InStage;
    MovementConfig.FloorZ = Stage.FloorZ;
    CurrentSnapshot = FMatchStateSnapshot{};
    FrameHits = {};
    ResolvedHits = {};
    for (int32 Index = 0; Index < 2; ++Index)
    {
        FFighterSimState& Fighter = CurrentSnapshot.Fighters[Index];
        Fighter.Position.SetXY(Stage.SpawnXY[Index]);
        Fighter.Position.Z = Stage.FloorZ;
    }
    FCombatAxisFrame Axes[2];
    FCombatAxisSolver::UpdateAxes(CurrentSnapshot, Axes);
    FCombatAxisSolver::UpdateCameraReference(CurrentSnapshot);
}

void FFightingSimulation::InitializeMoveset(int32 FighterIndex, FBakedMoveset InMoveset)
{
    if (FighterIndex >= 0 && FighterIndex < 2)
    {
        Movesets[FighterIndex] = MoveTemp(InMoveset);
    }
}

void FFightingSimulation::EnableMatchFlow(bool bTraining)
{
    CurrentSnapshot.MatchFlow = {};
    CurrentSnapshot.MatchFlow.bEnabled = true;
    CurrentSnapshot.MatchFlow.bTraining = bTraining;
    FMatchFlowSolver::StartRound(CurrentSnapshot, Stage);
    if (bTraining)
    {
        CurrentSnapshot.MatchFlow.Phase = EMatchPhase::ActiveCombat;
    }
}

void FFightingSimulation::SetRoundTimer(int32 Frames)
{
    CurrentSnapshot.MatchTimerFrames = CurrentSnapshot.MatchFlow.RoundTimerFrames =
        FMath::Clamp(Frames, 0, 60 * kSimTickRate);
}

void FFightingSimulation::StepSimulation(const FFrameInputPair& SubmittedInputs, bool /*bIsResimulating*/, bool bTestMotion)
{
    FrameHits = {};
    ResolvedHits = {};
    constexpr int32 MaxFrame = std::numeric_limits<int32>::max();
    if (CurrentSnapshot.SimFrame == MaxFrame)
    {
        return;
    }
    ++CurrentSnapshot.SimFrame;
    const uint8 FrozenMask = bTestMotion ? 0 : FHitstopManager::Advance(CurrentSnapshot);
    FFrameInputPair Inputs = SubmittedInputs;
    const bool bMatchRules = CurrentSnapshot.MatchFlow.bEnabled && !bTestMotion;
    const EMatchPhase PhaseAtStart = CurrentSnapshot.MatchFlow.Phase;
    const bool bActiveCombat = !bMatchRules || FMatchFlowSolver::BeginFrame(CurrentSnapshot, Stage, FrozenMask);
    if (!bActiveCombat)
    {
        if (PhaseAtStart != EMatchPhase::KOSlowMo)
        {
            return;
        }
        Inputs = {{0, 0}, true};
    }
    if (!bMatchRules && CurrentSnapshot.MatchTimerFrames > 0)
    {
        --CurrentSnapshot.MatchTimerFrames;
    }

    for (int32 Index = 0; Index < 2; ++Index)
    {
        FFighterSimState& Fighter = CurrentSnapshot.Fighters[Index];
        if ((FrozenMask & (1u << Index)) == 0 && (!Inputs.bScreenRelative || bTestMotion) && Fighter.StateFrame < MaxFrame)
        {
            ++Fighter.StateFrame;
        }
        if (bTestMotion)
        {
            const int32 Direction = (Inputs.PlayerInput[Index] & 1u) != 0 ? 1 : -1;
            const int32 Degrees = (CurrentSnapshot.SimFrame % 360 + Index * 90) % 360;
            const int32 Drift = static_cast<int32>(CurrentSnapshot.RngState.Next() % 9u) - 4;
            Fighter.Velocity.X = FFixed32::FromInt(60 * Direction + Drift);
            Fighter.Velocity.Y = FFixed32::FromInt(40) * FFixedTrig::Sin(FFixed32::FromInt(Degrees));
            const FFixed32 FramesPerSecond = FFixed32::FromInt(kSimTickRate);
            Fighter.Position.X += Fighter.Velocity.X / FramesPerSecond;
            Fighter.Position.Y += Fighter.Velocity.Y / FramesPerSecond;
        }
    }

    if (!bTestMotion)
    {
        FCombatAxisFrame Axes[2];
        FCombatAxisSolver::UpdateAxes(CurrentSnapshot, Axes, FrozenMask);
        FFrameInputPair MovementInputs = Inputs;
        if (Inputs.bScreenRelative)
        {
            for (int32 Index = 0; Index < 2; ++Index)
            {
                FInputRingBuffer& Buffer = CurrentSnapshot.Fighters[Index].InputBuffer;
                const FFixedVec2& Forward = Axes[Index].ForwardAxis;
                const FFixedVec2& CameraRight = CurrentSnapshot.CameraRightAxis;
                uint16 Raw = Inputs.PlayerInput[Index];
                constexpr uint16 HeatChord = InputBit(EInputBit::RP_2) | InputBit(EInputBit::LK_3);
                FFighterSimState& Fighter = CurrentSnapshot.Fighters[Index];
                const bool bNewChord = (Raw & HeatChord) == HeatChord &&
                    !Fighter.bHeatChordHeld;
                Fighter.bHeatChordHeld = (Raw & HeatChord) == HeatChord;
                Fighter.bHeatChordConsumed &= Fighter.bHeatChordHeld;
                const bool bHeatPressed = bNewChord ||
                    ((Raw & InputBit(EInputBit::Heat)) && !(Buffer.GetFrame().RawMask & InputBit(EInputBit::Heat)));
                if (bMatchRules && bActiveCombat && bHeatPressed && !(FrozenMask & (1u << Index)) &&
                    IsActionable(Fighter.CurrentState) && FMatchFlowSolver::TryActivateHeat(Fighter, FMatchFlowSolver::HeatBurstFrames))
                {
                    Fighter.bHeatChordConsumed = bNewChord;
                    Buffer.ConsumeBufferedAction();
                }
                if (Fighter.bHeatChordConsumed)
                {
                    Raw &= ~HeatChord;
                }
                Buffer.Push(Raw, Forward, CameraRight);
            }
            for (int32 Index = 0; Index < 2; ++Index)
            {
                const FFixedVec2& Forward = Axes[Index].ForwardAxis;
                const FFixedVec2& CameraRight = CurrentSnapshot.CameraRightAxis;
                if (FrozenMask & (1u << Index))
                {
                    FFighterStateMachine::BufferStringFollowup(CurrentSnapshot.Fighters[Index], Movesets[Index]);
                    MovementInputs.PlayerInput[Index] = 0;
                    continue;
                }
                if (FGroundStateSolver::TickFighter(CurrentSnapshot.Fighters[Index], Movesets[Index], Axes[Index],
                        CurrentSnapshot.MatchFlow.bTraining) ||
                    FThrowSolver::TryStart(CurrentSnapshot, Index, Movesets[Index], Axes[Index]))
                {
                    MovementInputs.PlayerInput[Index] = 0;
                    continue;
                }
                MovementInputs.PlayerInput[Index] = ReadMovementInput(CurrentSnapshot.Fighters[Index],
                    FInputRingBuffer::IsOnLeftSide(Forward, CameraRight));
                MovementInputs.PlayerInput[Index] = FFighterStateMachine::TickFighter(CurrentSnapshot.Fighters[Index],
                    Movesets[Index], Axes[Index], MovementInputs.PlayerInput[Index]);
                FFighterSimState& Fighter = CurrentSnapshot.Fighters[Index];
                if (Fighter.HeatDashFrames > 0)
                {
                    --Fighter.HeatDashFrames;
                    const uint16 ForwardBit = static_cast<uint16>(EMovementInput::Forward);
                    if (IsActionable(Fighter.CurrentState) && (MovementInputs.PlayerInput[Index] & ForwardBit))
                    {
                        MovementInputs.PlayerInput[Index] |= static_cast<uint16>(EMovementInput::DashForward);
                        Fighter.HeatDashFrames = 0;
                    }
                }
            }
        }
        if (FrozenMask == 3)
        {
            if (Inputs.bScreenRelative)
            {
                FThrowSolver::Tick(CurrentSnapshot, Movesets, Stage, Axes, MovementConfig.PushRadius, true);
            }
            if (bMatchRules && bActiveCombat)
            {
                FMatchFlowSolver::FinishFrame(CurrentSnapshot, FrozenMask);
            }
            return;
        }
        const FFixedVec3 BeforeMovement[2] = {CurrentSnapshot.Fighters[0].Position, CurrentSnapshot.Fighters[1].Position};
        if (Inputs.bScreenRelative)
        {
            for (int32 Index = 0; Index < 2; ++Index)
            {
                if ((FrozenMask & (1u << Index)) == 0)
                {
                    FComboEngine::TickBeforeMovement(CurrentSnapshot.Fighters[Index]);
                }
            }
        }
        FMovementSolver::StepMovement(CurrentSnapshot, MovementInputs, Axes, MovementConfig, FrozenMask);
        if (Inputs.bScreenRelative)
        {
            FCombatAxisSolver::UpdateAxes(CurrentSnapshot, Axes, FrozenMask);
            FCombatCollisionSolver::ApplyAttackTracking(CurrentSnapshot, Movesets, Axes, FrozenMask);
            FMovementSolver::ApplyAttackRootMotion(CurrentSnapshot, Movesets, FrozenMask);
        }
        FStageCollisionSolver::ResolveStageBounds(CurrentSnapshot, Stage, MovementConfig.PushRadius);
        FMovementSolver::ResolvePushCylinders(CurrentSnapshot, MovementConfig, FrozenMask);
        if (!Stage.bIsInfiniteStage)
        {
            const FFixedVec2 BeforeReclamp[2] = {
                CurrentSnapshot.Fighters[0].Position.GetXY(), CurrentSnapshot.Fighters[1].Position.GetXY()};
            FStageCollisionSolver::ResolveStageBounds(CurrentSnapshot, Stage, MovementConfig.PushRadius);
            FStageCollisionSolver::ResolveWallPushTransfer(CurrentSnapshot, Stage, MovementConfig, BeforeReclamp, BeforeMovement, FrozenMask);
        }
        if (Inputs.bScreenRelative)
        {
            for (int32 Index = 0; Index < 2; ++Index)
            {
                if (FrozenMask & (1u << Index))
                {
                    continue;
                }
                FFighterSimState& Fighter = CurrentSnapshot.Fighters[Index];
                const EFighterState Before = Fighter.CurrentState;
                FFighterStateMachine::FinishMovement(Fighter);
                FComboEngine::FinishMovement(Fighter, Stage.FloorZ);
                if (Before != EFighterState::Grounded && Fighter.CurrentState == EFighterState::Grounded)
                {
                    const int32 Other = 1 - Index;
                    const FCombatAxisFrame LandingAxis = FCombatAxisSolver::BuildAxis(Fighter.Position.GetXY(),
                        CurrentSnapshot.Fighters[Other].Position.GetXY(), Fighter.SavedForwardAxis);
                    FGroundStateSolver::OnLanded(Fighter, LandingAxis, Stage.FloorZ);
                }
            }
            for (int32 Index = 0; Index < 2; ++Index)
            {
                const FFighterSimState& Fighter = CurrentSnapshot.Fighters[Index];
                if ((FrozenMask & (1u << Index)) == 0 &&
                    (Fighter.CurrentState == EFighterState::AirborneLaunch || Fighter.CurrentState == EFighterState::TornadoSpin) &&
                    Fighter.Velocity.GetXY() != FFixedVec2{})
                {
                    FCombatResolutionSolver::TryWallSplat(CurrentSnapshot, Index, Stage,
                        Fighter.Velocity.GetXY(), MovementConfig.PushRadius, false);
                }
            }
        }
        FCombatAxisSolver::UpdateAxes(CurrentSnapshot, Axes, FrozenMask);
        if (Inputs.bScreenRelative && bActiveCombat)
        {
            const bool bWasThrowLocked = CurrentSnapshot.ThrowLock.bActive;
            FThrowSolver::Tick(CurrentSnapshot, Movesets, Stage, Axes, MovementConfig.PushRadius, FrozenMask != 0);
            FrameHits = FCombatCollisionSolver::EvaluateCombatHits(CurrentSnapshot, Movesets, FrozenMask);
            ResolvedHits = FCombatResolutionSolver::ResolveHits(CurrentSnapshot, FrameHits, Movesets, Stage, Axes, MovementConfig.PushRadius);
            FHitstopManager::Apply(CurrentSnapshot, ResolvedHits, Movesets);
            if (bWasThrowLocked && !CurrentSnapshot.ThrowLock.bActive &&
                (CurrentSnapshot.Fighters[0].Health <= 0 || CurrentSnapshot.Fighters[1].Health <= 0))
            {
                CurrentSnapshot.GlobalHitstopFrames = 16;
            }
        }
        FCombatAxisSolver::UpdateCameraReference(CurrentSnapshot);
    }
    if (bMatchRules && bActiveCombat)
    {
        FMatchFlowSolver::FinishFrame(CurrentSnapshot, FrozenMask, Stage.FloorZ);
    }
}

void FFightingSimulation::SaveState(FMatchStateSnapshot& OutSnapshot) const
{
    OutSnapshot = CurrentSnapshot;
}

void FFightingSimulation::LoadState(const FMatchStateSnapshot& InSnapshot)
{
    CurrentSnapshot = InSnapshot;
    FrameHits = {};
    ResolvedHits = {};
}
