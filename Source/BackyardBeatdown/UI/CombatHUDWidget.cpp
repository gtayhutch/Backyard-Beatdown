#include "CombatHUDWidget.h"
#include "../SimCore/Types/SimTypes.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Styling/CoreStyle.h"

namespace
{
    FHUDFighterViewModel MakeFighterModel(const FMatchStateSnapshot& Snapshot, int32 Side)
    {
        const FFighterSimState& Fighter = Snapshot.Fighters[Side];
        const FComboState& Combo = Snapshot.Fighters[1 - Side].ComboState;
        const float MaxHealth = FMath::Max(1, Fighter.MaxHealth);
        return {
            FMath::Clamp(Fighter.Health / MaxHealth, 0.0f, 1.0f),
            FMath::Clamp(Fighter.RecoverableHealth / MaxHealth, 0.0f, 1.0f),
            static_cast<float>(Fighter.HeatFramesRemaining) / FMath::Max(1, Fighter.HeatDurationFrames),
            Fighter.bInRage, Fighter.bInHeat, Snapshot.MatchFlow.RoundWins[Side], Combo.HitCount, Combo.TotalComboDamage
        };
    }

    FText FighterStatus(const FHUDFighterViewModel& Fighter, int32 Side)
    {
        FString Status = FString::Printf(TEXT("P%d   %s"), Side + 1, *FString::ChrN(Fighter.RoundWins, TCHAR(0x25CF)));
        if (Fighter.bInRage)
        {
            Status += TEXT("   RAGE");
        }
        if (Fighter.ComboHitCount > 1)
        {
            Status += FString::Printf(TEXT("   %d HITS / %d DMG"), Fighter.ComboHitCount, Fighter.ComboDamage);
        }
        return FText::FromString(Status);
    }
}

FHUDViewModel FHUDViewModel::FromSnapshot(const FMatchStateSnapshot& Snapshot)
{
    const FMatchFlowState& Flow = Snapshot.MatchFlow;
    FHUDViewModel Model;
    Model.FighterOne = MakeFighterModel(Snapshot, 0);
    Model.FighterTwo = MakeFighterModel(Snapshot, 1);
    Model.TimerSeconds = (Flow.RoundTimerFrames + kSimTickRate - 1) / kSimTickRate;
    Model.RoundNumber = Flow.RoundNumber;
    Model.Phase = static_cast<uint8>(Flow.Phase);
    if (Flow.bTraining)
    {
        Model.RoundStatusText = FText::FromString(TEXT("TRAINING"));
        return Model;
    }
    Model.RoundStatusText = FText::FromString(FString::Printf(TEXT("ROUND %d"), Flow.RoundNumber));
    switch (Flow.Phase)
    {
    case EMatchPhase::RoundIntro:
        Model.ActiveBannerText = FText::FromString(
            FString::Printf(TEXT("ROUND %d"), Flow.RoundNumber));
        break;
    case EMatchPhase::ActiveCombat:
        if (Flow.PhaseFrame < 45)
        {
            Model.ActiveBannerText = FText::FromString(TEXT("FIGHT"));
        }
        break;
    case EMatchPhase::MatchOver:
        Model.ActiveBannerText = FText::FromString(FString::Printf(TEXT("PLAYER %d WINS"),
            Flow.RoundWins[0] > Flow.RoundWins[1] ? 1 : 2));
        Model.RoundStatusText = FText::FromString(TEXT("MATCH OVER   /   ENTER TO REMATCH"));
        break;
    case EMatchPhase::KOSlowMo:
    case EMatchPhase::RoundOver:
        switch (Flow.Finish)
        {
        case ERoundFinish::Knockout: Model.ActiveBannerText = FText::FromString(TEXT("K.O.")); break;
        case ERoundFinish::Perfect: Model.ActiveBannerText = FText::FromString(TEXT("PERFECT K.O.")); break;
        case ERoundFinish::DoubleKnockout: Model.ActiveBannerText = FText::FromString(TEXT("DOUBLE K.O.")); break;
        case ERoundFinish::TimeOver:
            Model.ActiveBannerText = FText::FromString(Flow.LastRoundWinner == 2 ? TEXT("TIME OVER / DRAW") : TEXT("TIME OVER"));
            break;
        default: break;
        }
        break;
    }
    return Model;
}

void UCombatHUDWidget::NativeOnInitialized()
{
    Super::NativeOnInitialized();
    if (!WidgetTree || WidgetTree->RootWidget)
    {
        return;
    }
    UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>();
    WidgetTree->RootWidget = Root;
    const auto Place = [Root](UWidget& Widget, float Left, float Top, float Right, float Height)
    {
        UCanvasPanelSlot* Slot = Root->AddChildToCanvas(&Widget);
        Slot->SetAnchors(FAnchors(Left, 0, Right, 0));
        Slot->SetOffsets(FMargin(0, Top, 0, Height));
    };
    const auto Bar = [this, &Place](float Left, float Right, float Top, float Height, FLinearColor Color, bool bRight, bool bOverlay)
    {
        UProgressBar* Widget = WidgetTree->ConstructWidget<UProgressBar>();
        Widget->SetFillColorAndOpacity(Color);
        Widget->SetBarFillType(bRight ? EProgressBarFillType::RightToLeft : EProgressBarFillType::LeftToRight);
        if (bOverlay)
        {
            FProgressBarStyle Style = Widget->GetWidgetStyle();
            Style.BackgroundImage.DrawAs = ESlateBrushDrawType::NoDrawType;
            Widget->SetWidgetStyle(Style);
        }
        Place(*Widget, Left, Top, Right, Height);
        return Widget;
    };
    const auto Label = [this, &Place](float Left, float Right, float Top, int32 Size, ETextJustify::Type Justify)
    {
        UTextBlock* Widget = WidgetTree->ConstructWidget<UTextBlock>();
        Widget->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), Size));
        Widget->SetJustification(Justify);
        Widget->SetShadowOffset(FVector2D(1, 2));
        Widget->SetShadowColorAndOpacity(FLinearColor::Black);
        Place(*Widget, Left, Top, Right, Size * 2.0f);
        return Widget;
    };
    P1Recoverable = Bar(.04f, .43f, 34, 19, FLinearColor(.30f, .34f, .37f), false, false);
    P2Recoverable = Bar(.57f, .96f, 34, 19, FLinearColor(.30f, .34f, .37f), true, false);
    P1Health = Bar(.04f, .43f, 34, 19, FLinearColor(.12f, .64f, .68f), false, true);
    P2Health = Bar(.57f, .96f, 34, 19, FLinearColor(.87f, .47f, .16f), true, true);
    P1Heat = Bar(.04f, .43f, 57, 5, FLinearColor(1.f, .51f, .08f), false, false);
    P2Heat = Bar(.57f, .96f, 57, 5, FLinearColor(1.f, .51f, .08f), true, false);
    P1Status = Label(.04f, .43f, 68, 15, ETextJustify::Left);
    P2Status = Label(.57f, .96f, 68, 15, ETextJustify::Right);
    P1Callout = Label(.04f, .43f, 102, 19, ETextJustify::Left);
    P2Callout = Label(.57f, .96f, 102, 19, ETextJustify::Right);
    Timer = Label(.43f, .57f, 20, 44, ETextJustify::Center);
    RoundStatus = Label(.24f, .76f, 78, 13, ETextJustify::Center);
    Banner = Label(.12f, .88f, 158, 55, ETextJustify::Center);
}

void UCombatHUDWidget::UpdateFromViewModel(const FHUDViewModel& Model)
{
    if (P1Health) { P1Health->SetPercent(Model.FighterOne.HealthPercent); }
    if (P2Health) { P2Health->SetPercent(Model.FighterTwo.HealthPercent); }
    if (P1Recoverable) { P1Recoverable->SetPercent(Model.FighterOne.HealthPercent + Model.FighterOne.RecoverableHealthPercent); }
    if (P2Recoverable) { P2Recoverable->SetPercent(Model.FighterTwo.HealthPercent + Model.FighterTwo.RecoverableHealthPercent); }
    if (P1Heat) { P1Heat->SetPercent(Model.FighterOne.HeatPercent); }
    if (P2Heat) { P2Heat->SetPercent(Model.FighterTwo.HeatPercent); }
    if (P1Status) { P1Status->SetText(FighterStatus(Model.FighterOne, 0)); }
    if (P2Status) { P2Status->SetText(FighterStatus(Model.FighterTwo, 1)); }
    if (Timer) { Timer->SetText(FText::AsNumber(Model.TimerSeconds)); }
    if (RoundStatus) { RoundStatus->SetText(Model.RoundStatusText); }
    if (Banner) { Banner->SetText(Model.ActiveBannerText); }
    OnViewModelUpdated(Model);
}

void UCombatHUDWidget::ShowCalloutBanner(int32 Side, FText CalloutText)
{
    if (Side < 0 || Side > 1)
    {
        return;
    }
    if (UTextBlock* Text = Side == 0 ? P1Callout.Get() : P2Callout.Get())
    {
        Text->SetText(CalloutText);
        CalloutSeconds[Side] = 1.0f;
    }
}

void UCombatHUDWidget::NativeTick(const FGeometry& Geometry, float DeltaSeconds)
{
    Super::NativeTick(Geometry, DeltaSeconds);
    for (int32 Side = 0; Side < 2; ++Side)
    {
        if (CalloutSeconds[Side] > 0 && (CalloutSeconds[Side] -= DeltaSeconds) <= 0)
        {
            if (UTextBlock* Text = Side == 0 ? P1Callout.Get() : P2Callout.Get())
            {
                Text->SetText(FText::GetEmpty());
            }
        }
    }
}
