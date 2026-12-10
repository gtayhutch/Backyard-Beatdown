#include "TrainingModeManager.h"
#include "../Presentation/FightingMatchManager.h"
#include "../SimCore/Combat/GroundStateSolver.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"

namespace
{
    constexpr int32 SlotCount = 3;
    constexpr int32 DummyBehaviorCount = static_cast<int32>(EDummyBehavior::WakeupTechRollRight) + 1;
}

AFightingMatchManager& UTrainingModeManager::Match() const
{
    return *CastChecked<AFightingMatchManager>(GetOwner());
}

void UTrainingModeManager::ReadControls(const APlayerController& Controller)
{
    const bool bShift = Controller.IsInputKeyDown(EKeys::LeftShift) || Controller.IsInputKeyDown(EKeys::RightShift);
    if (Controller.WasInputKeyJustPressed(EKeys::F2)) { ResetPositions(0); }
    if (Controller.WasInputKeyJustPressed(EKeys::F3)) { ResetPositions(-1); }
    if (Controller.WasInputKeyJustPressed(EKeys::F4)) { ResetPositions(1); }
    if (Controller.WasInputKeyJustPressed(EKeys::F5)) { SaveLabState(); }
    if (Controller.WasInputKeyJustPressed(EKeys::F6)) { LoadLabState(); }
    if (Controller.WasInputKeyJustPressed(EKeys::F7)) { ToggleRecord(SelectedSlot); }
    if (Controller.WasInputKeyJustPressed(EKeys::F8))
    {
        if (bShift) { RandomSlotPlayback(); }
        else { PlaySlot(SelectedSlot); }
    }
    if (Controller.WasInputKeyJustPressed(EKeys::F9))
    {
        if (bShift) { SetReversal(!bReversal); }
        else { SetDummyBehavior(static_cast<EDummyBehavior>((static_cast<int32>(DummyBehavior) + 1) % DummyBehaviorCount)); }
    }
    if (Controller.WasInputKeyJustPressed(EKeys::F10) && RecordingSlot < 0)
    {
        SelectedSlot = (SelectedSlot + 1) % SlotCount;
    }
}

void UTrainingModeManager::ResetPositions(int32 WallSide)
{
    AFightingMatchManager& Manager = Match();
    FMatchStateSnapshot State = Manager.GetCurrentSnapshot();
    const FBakedStage& Stage = Manager.GetBakedStage();
    const FFixed32 Radius = Manager.GetMovementConfig().PushRadius;
    FMatchFlowSolver::StartRound(State, Stage);
    State.MatchFlow.Phase = EMatchPhase::ActiveCombat;
    if (WallSide != 0 && Stage.WallCount > 0)
    {
        int32 Best = 0;
        FFixed32 BestProjection = FFixed32::FromRaw(MIN_int32);
        const FFixedVec2 Side = State.CameraRightAxis * FFixed32::FromInt(WallSide > 0 ? 1 : -1);
        for (int32 Index = 0; Index < Stage.WallCount; ++Index)
        {
            const FFixed32 Projection = (-Stage.Walls[Index].InwardNormal).Dot(Side);
            if (Projection > BestProjection)
            {
                BestProjection = Projection;
                Best = Index;
            }
        }
        const FBakedWallSegment& Wall = Stage.Walls[Best];
        const FFixedVec2 Second = (Wall.Start + Wall.End) * FFixed32::FromRaw(500) + Wall.InwardNormal * Radius;
        State.Fighters[1].Position.SetXY(Second);
        State.Fighters[0].Position.SetXY(Second + Wall.InwardNormal * FFixed32::FromInt(140));
        FStageCollisionSolver::ResolveStageBounds(State, Stage, Radius);
        FCombatAxisFrame Axes[2];
        FCombatAxisSolver::UpdateAxes(State, Axes);
        FCombatAxisSolver::UpdateCameraReference(State);
    }
    ResetPlayback();
    bDummyHasTakenHit = false;
    Manager.LoadState(State);
}

void UTrainingModeManager::SaveLabState()
{
    Match().SaveState(SavedLabSnapshot);
    SavedBehavior = DummyBehavior;
    SavedRng = PlaybackRng;
    SavedPlaybackSlot = PlaybackSlot;
    SavedPlaybackIndex = PlaybackIndex;
    bSavedDummyHasTakenHit = bDummyHasTakenHit;
    bSavedReversal = bReversal;
    bHasSavedLabState = true;
}

bool UTrainingModeManager::LoadLabState()
{
    if (!bHasSavedLabState)
    {
        return false;
    }
    Match().LoadState(SavedLabSnapshot);
    RecordingSlot = -1;
    DummyBehavior = SavedBehavior;
    PlaybackRng = SavedRng;
    PlaybackSlot = SavedPlaybackSlot;
    PlaybackIndex = SavedPlaybackIndex;
    bDummyHasTakenHit = bSavedDummyHasTakenHit;
    bReversal = bSavedReversal;
    return true;
}

void UTrainingModeManager::SetDummyBehavior(EDummyBehavior Behavior)
{
    DummyBehavior = Behavior;
    bDummyHasTakenHit = false;
}

void UTrainingModeManager::ResetPlayback()
{
    RecordingSlot = PlaybackSlot = -1;
    PlaybackIndex = 0;
}

void UTrainingModeManager::ToggleRecord(int32 SlotIndex)
{
    if (SlotIndex < 0 || SlotIndex >= SlotCount)
    {
        return;
    }
    const bool bWasRecording = RecordingSlot == SlotIndex;
    ResetPlayback();
    if (!bWasRecording)
    {
        RecordingSlot = SlotIndex;
        Slots[SlotIndex].NumFrames = 0;
    }
}

bool UTrainingModeManager::PlaySlot(int32 SlotIndex)
{
    if (GetRecordedFrames(SlotIndex) == 0)
    {
        return false;
    }
    ResetPlayback();
    PlaybackSlot = SlotIndex;
    return true;
}

bool UTrainingModeManager::RandomSlotPlayback()
{
    int32 Available[SlotCount]{};
    int32 Count = 0;
    for (int32 Index = 0; Index < SlotCount; ++Index)
    {
        if (GetRecordedFrames(Index) > 0)
        {
            Available[Count++] = Index;
        }
    }
    return Count > 0 && PlaySlot(Available[PlaybackRng.Next() % Count]);
}

int32 UTrainingModeManager::GetRecordedFrames(int32 SlotIndex) const
{
    return SlotIndex >= 0 && SlotIndex < SlotCount ? Slots[SlotIndex].NumFrames : 0;
}

bool UTrainingModeManager::AllowsNeutralGuard() const
{
    return RecordingSlot >= 0 || PlaybackSlot >= 0 || DummyBehavior == EDummyBehavior::GuardAll ||
        (DummyBehavior == EDummyBehavior::GuardAfterFirstHit && bDummyHasTakenHit);
}

uint16 UTrainingModeManager::MakeDummyInput(const FMatchStateSnapshot& State) const
{
    const FFighterSimState& Dummy = State.Fighters[1];
    switch (DummyBehavior)
    {
    case EDummyBehavior::Crouch:
        return InputBit(EInputBit::Down);
    case EDummyBehavior::GuardAfterFirstHit:
    case EDummyBehavior::GuardAll:
        if (AllowsNeutralGuard())
        {
            const FFixedVec2 Axis = State.Fighters[0].Position.GetXY() - Dummy.Position.GetXY();
            const bool bLeft = FInputRingBuffer::IsOnLeftSide(Axis, State.CameraRightAxis);
            const FBakedMove* Move = Match().GetBakedMoveset(0).GetMove(State.Fighters[0].ActiveMoveID);
            return InputBit(bLeft ? EInputBit::Left : EInputBit::Right) |
                (Move && Move->HitLevel == EHitLevel::Low ? InputBit(EInputBit::Down) : 0);
        }
        return 0;
    case EDummyBehavior::SidestepLeft:
        return State.SimFrame % 24 < 2 ? InputBit(EInputBit::Up) : 0;
    case EDummyBehavior::SidestepRight:
        return State.SimFrame % 24 < 2 ? InputBit(EInputBit::Down) : 0;
    case EDummyBehavior::WakeupTechRollLeft:
    case EDummyBehavior::WakeupTechRollRight:
        if (IsGrounded(Dummy.CurrentState) && Dummy.bImpactTechWindow)
        {
            return InputBit(DummyBehavior == EDummyBehavior::WakeupTechRollLeft ? EInputBit::LP_1 : EInputBit::LK_3);
        }
        return 0;
    default:
        return 0;
    }
}

FFrameInputPair UTrainingModeManager::RouteInputs(FFrameInputPair Inputs)
{
    Inputs.bScreenRelative = true;
    const FMatchStateSnapshot& State = Match().GetCurrentSnapshot();
    const FFighterSimState& Dummy = State.Fighters[1];
    if (RecordingSlot >= 0)
    {
        FRecordedInputSlot& Slot = Slots[RecordingSlot];
        Inputs.PlayerInput[1] = Inputs.PlayerInput[0];
        Inputs.PlayerInput[0] = 0;
        Slot.Frames[Slot.NumFrames++] = Inputs.PlayerInput[1];
        if (Slot.NumFrames == FRecordedInputSlot::Capacity)
        {
            RecordingSlot = -1;
        }
        return Inputs;
    }
    if (bReversal && PlaybackSlot < 0 && State.GlobalHitstopFrames == 0 && Dummy.HitstopFrames == 0)
    {
        const bool bStunExit = Dummy.StunRemainingFrames == 1 &&
            (Dummy.CurrentState == EFighterState::Hitstun || Dummy.CurrentState == EFighterState::CounterHitStun ||
             Dummy.CurrentState == EFighterState::BlockstunHighMid || Dummy.CurrentState == EFighterState::BlockstunLow);
        const bool bWakeupExit = Dummy.CurrentState == EFighterState::Wakeup &&
            Dummy.StateFrame + 1 >= FGroundStateSolver::GetWakeupDuration(Dummy.ActiveWakeupOption);
        if (bStunExit || bWakeupExit)
        {
            PlaySlot(0);
        }
    }
    if (PlaybackSlot >= 0)
    {
        const FRecordedInputSlot& Slot = Slots[PlaybackSlot];
        if (PlaybackIndex < Slot.NumFrames)
        {
            Inputs.PlayerInput[1] = Slot.Frames[PlaybackIndex++];
            return Inputs;
        }
        ResetPlayback();
    }
    Inputs.PlayerInput[1] = MakeDummyInput(State);
    return Inputs;
}

void UTrainingModeManager::ObserveFrame(const FResolvedFrameHits& Hits)
{
    for (int32 Index = 0; Index < Hits.Count; ++Index)
    {
        if (Hits.Hits[Index].Hit.DefenderIndex == 1 && Hits.Hits[Index].Outcome != EHitOutcome::Blocked)
        {
            bDummyHasTakenHit = true;
        }
    }
    if (!Match().GetCurrentSnapshot().Fighters[1].TrainingRecoveryFrames)
    {
        bDummyHasTakenHit = false;
    }
}

FString UTrainingModeManager::GetStatus() const
{
    const FString Dummy = StaticEnum<EDummyBehavior>()->GetNameStringByValue(static_cast<int64>(DummyBehavior));
    FString Status = FString::Printf(TEXT("DUMMY  %s    SLOT %d  %df    REVERSAL %s"), *Dummy, SelectedSlot + 1,
        Slots[SelectedSlot].NumFrames, bReversal ? TEXT("ON") : TEXT("OFF"));
    if (RecordingSlot >= 0)
    {
        Status += FString::Printf(TEXT("    REC %d/300"), Slots[RecordingSlot].NumFrames);
    }
    else if (PlaybackSlot >= 0)
    {
        Status += FString::Printf(TEXT("    PLAY %d/%d"), PlaybackIndex, Slots[PlaybackSlot].NumFrames);
    }
    return Status;
}
