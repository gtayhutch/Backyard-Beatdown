#include "TrainingOverlayWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

namespace
{
    FLinearColor StateColor(EFighterState State)
    {
        switch (State)
        {
        case EFighterState::AttackStartup:
        case EFighterState::ThrowStartup: return {.20f, .45f, .94f};
        case EFighterState::AttackActive: return {.92f, .21f, .22f};
        case EFighterState::AttackRecovery: return {.22f, .76f, .90f};
        case EFighterState::BlockstunHighMid:
        case EFighterState::BlockstunLow: return {.95f, .77f, .18f};
        case EFighterState::Hitstun:
        case EFighterState::CounterHitStun:
        case EFighterState::AirborneLaunch:
        case EFighterState::TornadoSpin:
        case EFighterState::WallSplat:
        case EFighterState::Grounded:
        case EFighterState::ThrowLocked: return {1.0f, .40f, .13f};
        default: return {.24f, .27f, .30f};
        }
    }

    FString DisplayInput(const FSimInputFrame& Input, int32 Frames)
    {
        FString Buttons;
        for (int32 Index = 0; Index < 4; ++Index)
        {
            if (Input.HeldButtons & (1u << Index))
            {
                if (!Buttons.IsEmpty()) { Buttons += TEXT("+"); }
                Buttons.AppendInt(Index + 1);
            }
        }
        if (Input.RawMask & InputBit(EInputBit::Heat)) { Buttons += TEXT(" HEAT"); }
        if (Input.RawMask & InputBit(EInputBit::Rage)) { Buttons += TEXT(" RAGE"); }
        return FString::Printf(TEXT("%d    %-8s   %df"), static_cast<int32>(Input.NumpadDir), *Buttons, Frames);
    }
}

void UTrainingOverlayWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    if (WidgetTree && !WidgetTree->RootWidget)
    {
        WidgetTree->RootWidget = WidgetTree->ConstructWidget<UCanvasPanel>();
    }
}

void UTrainingOverlayWidget::CaptureFrame(const FMatchStateSnapshot& State, const FResolvedFrameHits& Hits,
    const FBakedMoveset& First, const FBakedMoveset& Second)
{
    const FBakedMoveset* Movesets[2] = {&First, &Second};
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const FFighterSimState& Fighter = State.Fighters[Side];
        FTrainingFrameDataReadout& Data = FighterData[Side];
        const FBakedMove* Move = Movesets[Side]->GetMove(Fighter.ActiveMoveID);
        if (Move)
        {
            Data.StartupFrames = Move->StartupFrames;
            Data.ActiveFrames = Move->ActiveFrames;
            Data.RecoveryFrames = Move->RecoveryFrames;
            Data.TotalFrames = Move->TotalFrames();
        }
        Data.CurrentStateFrame = Fighter.StateFrame;
        Data.State = Fighter.CurrentState;
        Timeline[Side][TimelineHead] = Fighter.CurrentState;
    }
    TimelineHead = (TimelineHead + 1) % TimelineLength;
    for (int32 Index = 0; Index < Hits.Count; ++Index)
    {
        const FResolvedHitResult& Hit = Hits.Hits[Index];
        if (Hit.StunFrames > 0)
        {
            FTrainingFrameDataReadout& Data = FighterData[Hit.Hit.AttackerIndex];
            Data.FrameAdvantage = Hit.FrameAdvantage;
            Data.bHasAdvantage = true;
        }
    }
    const FSimInputFrame& Latest = State.Fighters[0].InputBuffer.GetFrame();
    FInputEntry& Last = Inputs[InputHead];
    if (InputCount > 0 && Last.Input.RawMask == Latest.RawMask && Last.Input.NumpadDir == Latest.NumpadDir)
    {
        Last.Frames += Last.Frames < MAX_int32;
    }
    else
    {
        InputHead = (InputHead + 1) % InputHistoryLength;
        Inputs[InputHead] = {Latest, 1};
        InputCount = FMath::Min(InputCount + 1, InputHistoryLength);
    }
    OnFrameDataUpdated(FighterData[0], FighterData[1]);
}

void UTrainingOverlayWidget::ResetHistory()
{
    for (int32 Side = 0; Side < 2; ++Side)
    {
        FighterData[Side] = {};
        for (EFighterState& State : Timeline[Side]) { State = EFighterState::Idle; }
    }
    TimelineHead = InputCount = InputHead = 0;
}

int32 UTrainingOverlayWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling,
    FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const
{
    Layer = Super::NativePaint(Args, Geometry, Culling, Elements, Layer, Style, bParentEnabled);
    const FVector2f Size(Geometry.GetLocalSize());
    const auto Box = [&Elements, &Geometry, Layer](float X, float Y, float W, float H, FLinearColor Color)
    {
        FSlateDrawElement::MakeBox(Elements, Layer + 1,
            Geometry.ToPaintGeometry(FVector2f(W, H), FSlateLayoutTransform(FVector2f(X, Y))),
            FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")), ESlateDrawEffect::None, Color);
    };
    const auto Label = [&Elements, &Geometry, Layer](float X, float Y, const FString& Text, int32 PointSize, FLinearColor Color)
    {
        FSlateDrawElement::MakeText(Elements, Layer + 2,
            Geometry.ToPaintGeometry(FVector2f(1, 1), FSlateLayoutTransform(FVector2f(X, Y))),
            Text, FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), PointSize), ESlateDrawEffect::None, Color);
    };
    const FLinearColor Panel(.025f, .030f, .040f, .90f);
    const FLinearColor Secondary(.70f, .76f, .80f);
    const float InputY = FMath::Max(120.0f, Size.Y - (InputHistoryLength * 18 + 156));
    Box(24, InputY, 175, 34 + 18.0f * InputCount, Panel);
    Label(34, InputY + 7, TEXT("P1 INPUT HISTORY"), 13, Secondary);
    for (int32 Age = 0; Age < InputCount; ++Age)
    {
        const FInputEntry& Entry = Inputs[(InputHead - Age + InputHistoryLength) % InputHistoryLength];
        Label(35, InputY + 30 + Age * 18, DisplayInput(Entry.Input, Entry.Frames), 13, FLinearColor::White);
    }
    const float PanelWidth = Size.X - 48;
    const float Bottom = Size.Y - 124;
    Box(24, Bottom, PanelWidth, 112, Panel);
    const float TrackWidth = (PanelWidth - 48) * 0.5f;
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const float X = 36 + Side * (TrackWidth + 24);
        const FTrainingFrameDataReadout& Data = FighterData[Side];
        const FString State = StaticEnum<EFighterState>()->GetNameStringByValue(static_cast<int64>(Data.State));
        Label(X, Bottom + 7, FString::Printf(TEXT("P%d   %s %d   |   S %d   A %d   R %d   TOTAL %d"),
            Side + 1, *State, Data.CurrentStateFrame, Data.StartupFrames, Data.ActiveFrames, Data.RecoveryFrames, Data.TotalFrames),
            13, FLinearColor::White);
        if (Data.bHasAdvantage)
        {
            const FLinearColor Color = Data.FrameAdvantage > 0 ? FLinearColor(.35f, 1, .49f) :
                Data.FrameAdvantage < 0 ? FLinearColor(1, .38f, .36f) : FLinearColor::White;
            Label(X, Bottom + 27, FString::Printf(TEXT("%+d ON CONTACT"), Data.FrameAdvantage), 13, Color);
        }
        const float Cell = TrackWidth / TimelineLength;
        for (int32 Index = 0; Index < TimelineLength; ++Index)
        {
            Box(X + Index * Cell, Bottom + 49, FMath::Max(1.0f, Cell - 1.0f), 10,
                StateColor(Timeline[Side][(TimelineHead + Index) % TimelineLength]));
        }
    }
    Label(36, Bottom + 65, TrainingStatus, 13, FLinearColor::White);
    Label(36, Bottom + 87, TEXT("F1 Boxes   F2 Center   F3/4 Walls   F5/6 Save/Load   F7 Record   F8 Play   F9 Dummy   F10 Slot"),
        12, Secondary);
    return Layer + 2;
}
