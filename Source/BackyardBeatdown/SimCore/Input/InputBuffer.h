#pragma once

#include "SimInputTypes.h"
#include "../Math/FixedMath.h"

struct FInputRingBuffer
{
    static constexpr int32 Capacity = 60;
    static constexpr int32 ActionLifetime = 12;

    FSimInputFrame Frames[Capacity]{};
    FBufferedAction PendingAction{};
    int32 HeadIndex = 0;
    int32 FrameCount = 0;
    uint16 PrevButtonMask = 0;
    uint8 ConsumedButtonMask = 0;
    uint8 LastCombinedButtons = 0;

    void Push(uint16 RawMask, const FFixedVec2& FighterForwardAxis, const FFixedVec2& CameraRightAxis,
        ESOCDMode SOCDMode = ESOCDMode::Neutral);
    const FSimInputFrame& GetFrame(int32 Age = 0) const;
    int32 GetDirectionHoldFrames(int32 Age = 0) const;
    uint8 GetCombinedButtons(int32 LeniencyFrames = 3) const;
    bool Matches(const FInputCommandQuery& Query) const;
    bool TapDirection(ENumpadDir Direction) const;
    bool DoubleTapDirection(ENumpadDir Direction, int32 WindowFrames = 12) const;
    void ConsumeBufferedAction();

    static bool IsOnLeftSide(const FFixedVec2& FighterForwardAxis, const FFixedVec2& CameraRightAxis);
    static ENumpadDir MapDirection(uint16 RawMask, bool bIsOnLeftSide, ESOCDMode SOCDMode = ESOCDMode::Neutral);

private:
    bool MatchesSequence(const ENumpadDir* Sequence, int32 Count, int32 Window) const;
};
