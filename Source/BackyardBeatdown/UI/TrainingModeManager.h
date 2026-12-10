#pragma once

#include "Components/ActorComponent.h"
#include "../SimCore/Types/SimTypes.h"
#include "TrainingModeManager.generated.h"

class AFightingMatchManager;
class APlayerController;

UENUM(BlueprintType)
enum class EDummyBehavior : uint8
{
    Stand, Crouch, GuardAll, GuardAfterFirstHit, SidestepLeft, SidestepRight, WakeupTechRollLeft, WakeupTechRollRight
};

struct FRecordedInputSlot
{
    static constexpr int32 Capacity = 300;
    uint16 Frames[Capacity]{};
    int32 NumFrames = 0;
};

UCLASS()
class BACKYARDBEATDOWN_API UTrainingModeManager : public UActorComponent
{
    GENERATED_BODY()

public:
    void ReadControls(const APlayerController& Controller);
    FFrameInputPair RouteInputs(FFrameInputPair Inputs);
    void ObserveFrame(const FResolvedFrameHits& Hits);
    void ResetPositions(int32 WallSide);
    void SaveLabState();
    bool LoadLabState();
    void SetDummyBehavior(EDummyBehavior Behavior);
    EDummyBehavior GetDummyBehavior() const { return DummyBehavior; }
    void ToggleRecord(int32 SlotIndex);
    bool PlaySlot(int32 SlotIndex);
    bool RandomSlotPlayback();
    void SetReversal(bool bEnabled) { bReversal = bEnabled; }
    bool AllowsNeutralGuard() const;
    int32 GetRecordedFrames(int32 SlotIndex) const;
    FString GetStatus() const;

private:
    AFightingMatchManager& Match() const;
    uint16 MakeDummyInput(const FMatchStateSnapshot& State) const;
    void ResetPlayback();

    FRecordedInputSlot Slots[3]{};
    FMatchStateSnapshot SavedLabSnapshot{};
    FSimRng PlaybackRng{};
    FSimRng SavedRng{};
    EDummyBehavior DummyBehavior = EDummyBehavior::Stand;
    EDummyBehavior SavedBehavior = EDummyBehavior::Stand;
    int32 SelectedSlot = 0;
    int32 RecordingSlot = -1;
    int32 PlaybackSlot = -1;
    int32 PlaybackIndex = 0;
    int32 SavedPlaybackSlot = -1;
    int32 SavedPlaybackIndex = 0;
    bool bHasSavedLabState = false;
    bool bDummyHasTakenHit = false;
    bool bSavedDummyHasTakenHit = false;
    bool bReversal = false;
    bool bSavedReversal = false;
};
