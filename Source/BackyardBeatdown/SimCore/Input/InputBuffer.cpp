#include "InputBuffer.h"

namespace
{
    constexpr uint8 LimbMask = 0xF;
    constexpr uint16 DirectionAndMacroMask = 0x0FFF;
}

bool FInputRingBuffer::IsOnLeftSide(const FFixedVec2& FighterForwardAxis, const FFixedVec2& CameraRightAxis)
{
    const FFixed32 Dot = FighterForwardAxis.Dot(CameraRightAxis);
    if (Dot != FFixed32{})
    {
        return Dot > FFixed32{};
    }
    return FighterForwardAxis.Cross2D(CameraRightAxis) >= FFixed32{};
}

ENumpadDir FInputRingBuffer::MapDirection(uint16 RawMask, bool bIsOnLeftSide, ESOCDMode SOCDMode)
{
    const bool bUp = (RawMask & InputBit(EInputBit::Up)) != 0;
    const bool bDown = (RawMask & InputBit(EInputBit::Down)) != 0;
    const bool bLeft = (RawMask & InputBit(EInputBit::Left)) != 0;
    const bool bRight = (RawMask & InputBit(EInputBit::Right)) != 0;
    const int32 Vertical = bUp && SOCDMode == ESOCDMode::UpPriority ? 1 : bUp - bDown;
    const int32 Horizontal = (bRight - bLeft) * (bIsOnLeftSide ? 1 : -1);
    return static_cast<ENumpadDir>(5 + 3 * Vertical + Horizontal);
}

void FInputRingBuffer::Push(uint16 RawMask, const FFixedVec2& FighterForwardAxis, const FFixedVec2& CameraRightAxis,
    ESOCDMode SOCDMode)
{
    RawMask &= DirectionAndMacroMask;
    uint8 Buttons = static_cast<uint8>((RawMask >> 4) & LimbMask);
    if (RawMask & InputBit(EInputBit::Macro_12))
    {
        Buttons |= 0x3;
    }
    if (RawMask & InputBit(EInputBit::Macro_34))
    {
        Buttons |= 0xC;
    }

    const uint8 Prev = static_cast<uint8>(PrevButtonMask);
    const uint8 Pressed = Buttons & ~Prev;
    Frames[HeadIndex] = {RawMask, MapDirection(RawMask, IsOnLeftSide(FighterForwardAxis, CameraRightAxis), SOCDMode),
        Pressed, static_cast<uint8>(Prev & ~Buttons), Buttons};
    HeadIndex = (HeadIndex + 1) % Capacity;
    FrameCount += FrameCount < Capacity;
    PrevButtonMask = Buttons;
    ConsumedButtonMask &= Buttons;
    LastCombinedButtons = Pressed ? GetCombinedButtons() : 0;

    if (PendingAction.RemainingBufferFrames > 0 && --PendingAction.RemainingBufferFrames == 0)
    {
        PendingAction = {};
    }
    if (Pressed)
    {
        const ENumpadDir Direction = GetFrame().NumpadDir;
        uint8 Motions = 0;
        for (uint8 RawMotion = static_cast<uint8>(EMotionType::DoubleTapForward);
            RawMotion <= static_cast<uint8>(EMotionType::JustFrame); ++RawMotion)
        {
            const EMotionType Motion = static_cast<EMotionType>(RawMotion);
            if (Matches({Motion, Direction, Pressed}))
            {
                Motions |= MotionBit(Motion);
            }
        }
        const uint8 ExactButtons = (Motions & MotionBit(EMotionType::JustFrame)) ? Pressed : 0;
        PendingAction = {ActionLifetime, Direction, LastCombinedButtons, Motions, ExactButtons};
    }
}

const FSimInputFrame& FInputRingBuffer::GetFrame(int32 Age) const
{
    static constexpr FSimInputFrame Empty{};
    return Age >= 0 && Age < FrameCount ? Frames[(HeadIndex + Capacity - 1 - Age) % Capacity] : Empty;
}

int32 FInputRingBuffer::GetDirectionHoldFrames(int32 Age) const
{
    if (Age < 0 || Age >= FrameCount)
    {
        return 0;
    }
    const ENumpadDir Direction = GetFrame(Age).NumpadDir;
    int32 Count = 1;
    while (Age + Count < FrameCount && GetFrame(Age + Count).NumpadDir == Direction)
    {
        ++Count;
    }
    return Count;
}

uint8 FInputRingBuffer::GetCombinedButtons(int32 LeniencyFrames) const
{
    const FSimInputFrame& Current = GetFrame();
    uint8 Combined = Current.NewlyPressedButtons & ~ConsumedButtonMask;
    if (Combined == 0)
    {
        return 0;
    }
    uint8 ContinuouslyHeld = Current.HeldButtons;
    for (int32 Age = 1; Age <= LeniencyFrames && Age < FrameCount; ++Age)
    {
        const FSimInputFrame& Earlier = GetFrame(Age);
        ContinuouslyHeld &= Earlier.HeldButtons;
        Combined |= Earlier.NewlyPressedButtons & ContinuouslyHeld & ~ConsumedButtonMask;
    }
    return Combined;
}

bool FInputRingBuffer::MatchesSequence(const ENumpadDir* Sequence, int32 Count, int32 Window) const
{
    if (GetFrame().NumpadDir != Sequence[Count - 1])
    {
        return false;
    }
    int32 Age = 0;
    for (int32 Element = Count - 1; Element >= 0; --Element)
    {
        if (Age >= FrameCount || GetFrame(Age).NumpadDir != Sequence[Element])
        {
            return false;
        }
        Age += GetDirectionHoldFrames(Age);
        if (Age - 1 > Window)
        {
            return false;
        }
    }
    return true;
}

bool FInputRingBuffer::DoubleTapDirection(ENumpadDir Direction, int32 WindowFrames) const
{
    const ENumpadDir Sequence[]{Direction, ENumpadDir::Neutral, Direction};
    return MatchesSequence(Sequence, 3, WindowFrames);
}

bool FInputRingBuffer::Matches(const FInputCommandQuery& Query) const
{
    constexpr ENumpadDir QCF[]{ENumpadDir::Down, ENumpadDir::DownForward, ENumpadDir::Forward};
    constexpr ENumpadDir QCB[]{ENumpadDir::Down, ENumpadDir::DownBack, ENumpadDir::Back};
    constexpr ENumpadDir CrouchDash[]{ENumpadDir::Forward, ENumpadDir::Neutral, ENumpadDir::Down, ENumpadDir::DownForward};
    const int32 Window = Query.WindowFrames;
    switch (Query.Motion)
    {
    case EMotionType::DoubleTapForward:
        return DoubleTapDirection(ENumpadDir::Forward, Window > 0 ? Window : 12);
    case EMotionType::DoubleTapBack:
        return DoubleTapDirection(ENumpadDir::Back, Window > 0 ? Window : 12);
    case EMotionType::QCF:
        return MatchesSequence(QCF, 3, Window > 0 ? Window : 14);
    case EMotionType::QCB:
        return MatchesSequence(QCB, 3, Window > 0 ? Window : 14);
    case EMotionType::CrouchDash:
        return MatchesSequence(CrouchDash, 4, Window > 0 ? Window : 16);
    case EMotionType::JustFrame:
        return Query.Buttons != 0 && GetFrame().NumpadDir == Query.Direction && GetFrame(1).NumpadDir != Query.Direction &&
            (GetFrame().NewlyPressedButtons & Query.Buttons) == Query.Buttons;
    default:
        return true;
    }
}

bool FInputRingBuffer::TapDirection(ENumpadDir Direction) const
{
    const int32 Held = GetDirectionHoldFrames(1);
    return GetFrame().NumpadDir != Direction && GetFrame(1).NumpadDir == Direction && Held >= 1 && Held <= 6;
}

void FInputRingBuffer::ConsumeBufferedAction()
{
    ConsumedButtonMask |= PendingAction.Buttons & GetFrame().HeldButtons;
    PendingAction = {};
}
