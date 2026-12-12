#include "BackyardPlayer.h"

#include "BackyardCatalog.h"
#include "BackyardSelectionStage.h"
#include "Brushes/SlateColorBrush.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/App.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "Widgets/Colors/SColorBlock.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
    const FLinearColor Ink(0.009f, 0.011f, 0.011f);
    const FLinearColor Paper(0.95f, 0.90f, 0.82f);
    const FLinearColor Accent(0.88f, 0.33f, 0.13f);
    const FLinearColor RosterAmber(0.97f, 0.54f, 0.24f);
    const FLinearColor RosterTeal(0.39f, 0.74f, 0.68f);
    const FLinearColor RosterMuted(0.59f, 0.62f, 0.61f);
    const FLinearColor RosterSurface(0.025f, 0.030f, 0.030f);

    class STitleScrim : public SLeafWidget
    {
    public:
        SLATE_BEGIN_ARGS(STitleScrim) {}
        SLATE_END_ARGS()

        void Construct(const FArguments&) {}

        FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

        int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&,
            FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle&, bool) const override
        {
            const float Width = Geometry.GetLocalSize().X;
            TArray<FSlateGradientStop> Stops{
                FSlateGradientStop(FVector2f(0, 0), Ink),
                FSlateGradientStop(FVector2f(Width * 0.30f, 0), FLinearColor(Ink.R, Ink.G, Ink.B, 0.97f)),
                FSlateGradientStop(FVector2f(Width * 0.62f, 0), FLinearColor(Ink.R, Ink.G, Ink.B, 0.20f)),
                FSlateGradientStop(FVector2f(Width, 0), FLinearColor(Ink.R, Ink.G, Ink.B, 0.09f))
            };
            FSlateDrawElement::MakeGradient(Elements, Layer, Geometry.ToPaintGeometry(),
                MoveTemp(Stops), Orient_Vertical);
            return Layer;
        }
    };

    class SSelectionShade : public SLeafWidget
    {
    public:
        SLATE_BEGIN_ARGS(SSelectionShade) {}
        SLATE_END_ARGS()

        void Construct(const FArguments&) { SetVisibility(EVisibility::HitTestInvisible); }
        FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }

        int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&,
            FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle&, bool) const override
        {
            const float Height = Geometry.GetLocalSize().Y;
            TArray<FSlateGradientStop> Stops{
                FSlateGradientStop(FVector2f(0, 0), FLinearColor(0.009f, 0.011f, 0.011f, 0.94f)),
                FSlateGradientStop(FVector2f(0, Height * 0.19f), FLinearColor(0.009f, 0.011f, 0.011f, 0.24f)),
                FSlateGradientStop(FVector2f(0, Height * 0.40f), FLinearColor(0.009f, 0.011f, 0.011f, 0.06f)),
                FSlateGradientStop(FVector2f(0, Height * 0.65f), FLinearColor(0.009f, 0.011f, 0.011f, 0.16f)),
                FSlateGradientStop(FVector2f(0, Height * 0.76f), FLinearColor(0.009f, 0.011f, 0.011f, 0.96f)),
                FSlateGradientStop(FVector2f(0, Height), Ink)
            };
            FSlateDrawElement::MakeGradient(Elements, Layer, Geometry.ToPaintGeometry(),
                MoveTemp(Stops), Orient_Horizontal);
            return Layer;
        }
    };

    TSharedRef<SWidget> ScaleToScreen(TSharedRef<SWidget> Content)
    {
        return SNew(SScaleBox)
            .Stretch(EStretch::ScaleToFit)
            [
                SNew(SBox).WidthOverride(1280).HeightOverride(720)
                [
                    Content
                ]
            ];
    }

    const FButtonStyle& ActionStyle(bool bPrimary)
    {
        static const FButtonStyle Primary = FButtonStyle()
            .SetNormal(FSlateColorBrush(Accent))
            .SetHovered(FSlateColorBrush(FLinearColor(1.0f, 0.48f, 0.22f)))
            .SetPressed(FSlateColorBrush(FLinearColor(0.72f, 0.24f, 0.09f)))
            .SetNormalPadding(FMargin(0))
            .SetPressedPadding(FMargin(0));
        static const FButtonStyle Secondary = FButtonStyle()
            .SetNormal(FSlateColorBrush(FLinearColor(0.045f, 0.054f, 0.053f)))
            .SetHovered(FSlateColorBrush(FLinearColor(0.095f, 0.11f, 0.108f)))
            .SetPressed(FSlateColorBrush(FLinearColor(0.070f, 0.078f, 0.077f)))
            .SetNormalPadding(FMargin(0))
            .SetPressedPadding(FMargin(0));
        return bPrimary ? Primary : Secondary;
    }

    TSharedRef<SButton> MenuAction(const TCHAR* Label, FOnClicked Handler, bool bPrimary = false)
    {
        return SNew(SButton)
            .ButtonStyle(&ActionStyle(bPrimary))
            .ContentPadding(FMargin(18, 0))
            .VAlign(VAlign_Center)
            .OnClicked(MoveTemp(Handler))
            [
                SNew(SBox).MinDesiredHeight(46).VAlign(VAlign_Center)
                [
                    SNew(STextBlock)
                    .Text(FText::FromString(Label))
                    .Font(FCoreStyle::GetDefaultFontStyle("Bold", 17))
                    .ColorAndOpacity(bPrimary ? Ink : Paper)
                ]
            ];
    }

    TSharedRef<SButton> RosterOption(const TCHAR* Label, FOnClicked Handler,
        TAttribute<bool> Selected, const FLinearColor& Mark)
    {
        return SNew(SButton)
            .ButtonStyle(&ActionStyle(false))
            .ContentPadding(FMargin(12, 5))
            .HAlign(HAlign_Center)
            .OnClicked(MoveTemp(Handler))
            [
                SNew(STextBlock)
                .Text(FText::FromString(Label))
                .Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
                .ColorAndOpacity_Lambda([Selected, Mark]() { return FSlateColor(Selected.Get() ? Mark : Paper); })
            ];
    }

    TSharedRef<SWidget> SelectionName(TAttribute<FText> Label, TAttribute<FText> Name, const FLinearColor& Color,
        EHorizontalAlignment Alignment)
    {
        const ETextJustify::Type Justification = Alignment == HAlign_Right ? ETextJustify::Right : ETextJustify::Left;
        return SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight().HAlign(Alignment)
            [
                SNew(STextBlock).Text(MoveTemp(Label))
                .Font(FCoreStyle::GetDefaultFontStyle("Bold", 12)).ColorAndOpacity(Color)
            ]
            + SVerticalBox::Slot().AutoHeight()
            [
                SNew(STextBlock).Text(MoveTemp(Name)).Justification(Justification)
                .Font(FCoreStyle::GetDefaultFontStyle("Bold", 33)).ColorAndOpacity(Paper)
                .ShadowOffset(FVector2D(1, 2)).ShadowColorAndOpacity(Ink)
            ];
    }
}

void ABackyardPlayerController::InitializeStudioLogo()
{
    static ConstructorHelpers::FObjectFinder<UTexture2D> Logo(
        TEXT("/Game/UI/GrittyStudiosLogo.GrittyStudiosLogo"));
    StudioLogo = Logo.Object;
    StudioLogoBrush.DrawAs = ESlateBrushDrawType::Image;
    StudioLogoBrush.SetResourceObject(StudioLogo);
    const float Width = 625.0f;
    const float Height = StudioLogo && StudioLogo->GetSizeX() > 0
        ? Width * StudioLogo->GetSizeY() / StudioLogo->GetSizeX() : Width * 0.5f;
    StudioLogoBrush.SetImageSize(FVector2f(Width, Height));
}

bool ABackyardPlayerController::IsTitleScreenVisible() const
{
    return MenuPage == EBackyardMenuPage::Title || MenuPage == EBackyardMenuPage::Join ||
        MenuPage == EBackyardMenuPage::Selection;
}

void ABackyardPlayerController::ShowSelection(EBackyardSelectionFlow Flow)
{
    HideMenu();
    SelectionFlow = Flow;
    bSelectingPartner = false;
    const bool bSolo = Flow == EBackyardSelectionFlow::Solo;
    const bool bHosting = Flow == EBackyardSelectionFlow::Host;
    if (!bHosting && FApp::CanEverRender())
    {
        SelectionStage = GetWorld()->SpawnActor<ABackyardSelectionStage>();
        if (SelectionStage)
        {
            SelectionStage->BuildStage(bSolo);
            SelectionStage->SetFighters(SelectedFighter, SelectedPartner);
        }
    }

    const TWeakObjectPtr<ABackyardPlayerController> WeakThis(this);
    const FSlateBrush* Solid = FCoreStyle::Get().GetBrush("WhiteBrush");
    TSharedRef<SVerticalBox> Actions = SNew(SVerticalBox);
    if (bSolo || bHosting)
    {
        TSharedRef<SHorizontalBox> Arenas = SNew(SHorizontalBox);
        for (int32 Index = 0; Index < BackyardCatalog::ArenaCount; ++Index)
        {
            Arenas->AddSlot().FillWidth(Index == 0 ? 1.32f : 1.f).Padding(0, 0, 5, 0)
            [
                RosterOption(BackyardCatalog::ArenaNames[Index], FOnClicked::CreateUObject(this, &ThisClass::ChooseArena, Index),
                    TAttribute<bool>::CreateLambda([WeakThis, Index]()
                    {
                        return WeakThis.IsValid() && WeakThis->SelectedArena == Index;
                    }), RosterAmber)
            ];
        }
        Actions->AddSlot().AutoHeight().Padding(0, 0, 0, 5)
        [
            SNew(STextBlock).Text(FText::FromString(TEXT("ARENA")))
            .Font(FCoreStyle::GetDefaultFontStyle("Bold", 10)).ColorAndOpacity(RosterMuted)
        ];
        Actions->AddSlot().AutoHeight().Padding(0, 0, 0, 11)[Arenas];
    }
    const TSharedRef<SButton> Confirm = MenuAction(bSolo ? TEXT("Start practice") :
        (bHosting ? TEXT("Host match") : TEXT("Lock in")), FOnClicked::CreateUObject(this, &ThisClass::ConfirmSelection), true);
    Actions->AddSlot().AutoHeight()
    [
        SNew(SHorizontalBox)
        + SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 7, 0)
        [
            MenuAction(Flow == EBackyardSelectionFlow::Online ? TEXT("Leave lobby") : TEXT("Back"),
                FOnClicked::CreateUObject(this, &ThisClass::BackFromSelection))
        ]
        + SHorizontalBox::Slot().FillWidth(1)[Confirm]
    ];
    Actions->AddSlot().AutoHeight()
    [
        SAssignNew(PracticeError, STextBlock)
        .Text(FText::FromString(TEXT("Could not start practice.")))
        .Visibility(EVisibility::Collapsed)
        .ColorAndOpacity(Paper)
    ];

    TSharedRef<SOverlay> Content = SNew(SOverlay);
    Content->AddSlot()[SNew(SSelectionShade)];
    Content->AddSlot().HAlign(HAlign_Fill).VAlign(VAlign_Top).Padding(45, 27)
    [
        SNew(SHorizontalBox)
        + SHorizontalBox::Slot().FillWidth(1)
        [
            SNew(STextBlock).Text(FText::FromString(bHosting ? TEXT("CHOOSE AN ARENA") : TEXT("FIGHTER SELECT")))
            .Font(FCoreStyle::GetDefaultFontStyle("Bold", 43)).ColorAndOpacity(Paper)
        ]
        + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
        [
            SNew(STextBlock).Text(FText::FromString(bSolo ? TEXT("SOLO PRACTICE") : TEXT("ONLINE MATCH")))
            .Font(FCoreStyle::GetDefaultFontStyle("Bold", 13)).ColorAndOpacity(RosterAmber)
        ]
    ];

    TSharedRef<SHorizontalBox> Deck = SNew(SHorizontalBox);
    TSharedPtr<SWidget> FirstFocus = Confirm;
    if (!bHosting)
    {
        Content->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(45, 264, 0, 0)
        [
            SelectionName(TAttribute<FText>::CreateLambda([WeakThis]()
            {
                const int32 Index = WeakThis.IsValid() ? WeakThis->SelectedFighter : 0;
                return FText::FromString(FString(TEXT("YOU   /   ")) + BackyardCatalog::Styles[Index].Name);
            }), TAttribute<FText>::CreateLambda([WeakThis]()
            {
                const int32 Index = WeakThis.IsValid() ? WeakThis->SelectedFighter : 0;
                return FText::FromString(FString(BackyardCatalog::FighterNames[Index]).ToUpper());
            }), RosterAmber, HAlign_Left)
        ];
        if (bSolo)
        {
            Content->AddSlot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(0, 264, 45, 0)
            [
                SelectionName(TAttribute<FText>::CreateLambda([WeakThis]()
            {
                const int32 Index = WeakThis.IsValid() ? WeakThis->SelectedPartner : 0;
                return FText::FromString(FString(TEXT("CPU PARTNER   /   ")) + BackyardCatalog::Styles[Index].Name);
            }), TAttribute<FText>::CreateLambda([WeakThis]()
                {
                    const int32 Index = WeakThis.IsValid() ? WeakThis->SelectedPartner : 0;
                    return FText::FromString(FString(BackyardCatalog::FighterNames[Index]).ToUpper());
                }), RosterTeal, HAlign_Right)
            ];
        }
        TSharedRef<SHorizontalBox> Tabs = SNew(SHorizontalBox);
        Tabs->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 18, 0)
        [
            SNew(STextBlock).Text(FText::FromString(TEXT("ROSTER")))
            .Font(FCoreStyle::GetDefaultFontStyle("Bold", 12)).ColorAndOpacity(RosterMuted)
        ];
        if (bSolo)
        {
            Tabs->AddSlot().AutoWidth().Padding(0, 0, 4, 0)
            [
                RosterOption(TEXT("Pick your fighter"), FOnClicked::CreateUObject(this, &ThisClass::SetSelectionSlot, false),
                    TAttribute<bool>::CreateLambda([WeakThis]() { return WeakThis.IsValid() && !WeakThis->bSelectingPartner; }), RosterAmber)
            ];
            Tabs->AddSlot().AutoWidth()
            [
                RosterOption(TEXT("Pick CPU partner"), FOnClicked::CreateUObject(this, &ThisClass::SetSelectionSlot, true),
                    TAttribute<bool>::CreateLambda([WeakThis]() { return WeakThis.IsValid() && WeakThis->bSelectingPartner; }), RosterTeal)
            ];
        }
        TSharedRef<SHorizontalBox> Cards = SNew(SHorizontalBox);
        const TWeakObjectPtr<ABackyardSelectionStage> WeakStage(SelectionStage);
        for (int32 Index = 0; Index < BackyardCatalog::FighterCount; ++Index)
        {
            TSharedRef<SButton> Card = SNew(SButton).ButtonStyle(&ActionStyle(false))
                .ContentPadding(0).HAlign(HAlign_Fill).VAlign(VAlign_Fill)
                .OnClicked(FOnClicked::CreateUObject(this, &ThisClass::ChooseRosterFighter, Index))
                [
                    SNew(SBorder).BorderImage(Solid).Padding(FMargin(2))
                    .BorderBackgroundColor_Lambda([WeakThis, Index]()
                    {
                        if (!WeakThis.IsValid())
                        {
                            return RosterSurface;
                        }
                        const int32 Active = WeakThis->bSelectingPartner ? WeakThis->SelectedPartner : WeakThis->SelectedFighter;
                        return Active == Index ? (WeakThis->bSelectingPartner ? RosterTeal : RosterAmber) : RosterSurface;
                    })
                    [
                        SNew(SVerticalBox)
                        + SVerticalBox::Slot().AutoHeight()
                        [
                            SNew(SBox).HeightOverride(106)
                            [
                                SNew(SOverlay)
                                + SOverlay::Slot()[SNew(SColorBlock).Color(RosterSurface)]
                                + SOverlay::Slot()
                                [
                                    SNew(SImage).Image_Lambda([WeakStage, Index]()
                                    {
                                        return WeakStage.IsValid() ? WeakStage->GetPortrait(Index) : nullptr;
                                    })
                                ]
                                + SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(7, 5)
                                [
                                    SNew(STextBlock).Text_Lambda([WeakThis, Index, bSolo]()
                                    {
                                        if (!WeakThis.IsValid())
                                        {
                                            return FText::GetEmpty();
                                        }
                                        const bool bYou = WeakThis->SelectedFighter == Index;
                                        const bool bCpu = bSolo && WeakThis->SelectedPartner == Index;
                                        return FText::FromString(bYou && bCpu ? TEXT("YOU + CPU") :
                                            bYou ? TEXT("YOU") : bCpu ? TEXT("CPU") : TEXT(""));
                                    })
                                    .Font(FCoreStyle::GetDefaultFontStyle("Bold", 9)).ColorAndOpacity(Paper)
                                    .ShadowOffset(FVector2D(1, 1)).ShadowColorAndOpacity(Ink)
                                ]
                            ]
                        ]
                        + SVerticalBox::Slot().AutoHeight()
                        [
                            SNew(SBorder).BorderImage(Solid).BorderBackgroundColor(Ink).Padding(FMargin(8, 5))
                            [
                                SNew(STextBlock)
                                .Text(FText::FromString(FString(BackyardCatalog::FighterNames[Index]).ToUpper()))
                                .Font(FCoreStyle::GetDefaultFontStyle("Bold", 12)).ColorAndOpacity(Paper)
                            ]
                        ]
                    ]
                ];
            Cards->AddSlot().FillWidth(1).Padding(0, 0, 6, 0)[Card];
            if (Index == SelectedFighter)
            {
                FirstFocus = Card;
            }
        }
        Deck->AddSlot().FillWidth(1).Padding(0, 0, 27, 0)
        [
            SNew(SVerticalBox)
            + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[Tabs]
            + SVerticalBox::Slot().AutoHeight()[Cards]
        ];
    }
    else
    {
        Deck->AddSlot().FillWidth(1)[SNullWidget::NullWidget];
    }
    Deck->AddSlot().AutoWidth().VAlign(VAlign_Bottom)
    [
        SNew(SBox).WidthOverride(470)[Actions]
    ];
    Content->AddSlot().HAlign(HAlign_Fill).VAlign(VAlign_Bottom).Padding(45, 0, 45, 25)
    [
        SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
        [
            SNew(SBox).HeightOverride(1)[SNew(SColorBlock).Color(FLinearColor(0.19f, 0.21f, 0.20f))]
        ]
        + SVerticalBox::Slot().AutoHeight()[Deck]
    ];
    PresentMenu(EBackyardMenuPage::Selection, ScaleToScreen(Content), FirstFocus);
}

FReply ABackyardPlayerController::SetSelectionSlot(bool bPartner)
{
    bSelectingPartner = bPartner && SelectionFlow == EBackyardSelectionFlow::Solo;
    return FReply::Handled();
}

FReply ABackyardPlayerController::ChooseRosterFighter(int32 Index)
{
    if (Index >= 0 && Index < BackyardCatalog::FighterCount)
    {
        (bSelectingPartner ? SelectedPartner : SelectedFighter) = Index;
        if (SelectionStage)
        {
            SelectionStage->SetFighters(SelectedFighter, SelectedPartner);
        }
    }
    return FReply::Handled();
}

FReply ABackyardPlayerController::ChooseArena(int32 Index)
{
    if (Index >= 0 && Index < BackyardCatalog::ArenaCount)
    {
        SelectedArena = Index;
    }
    return FReply::Handled();
}

void ABackyardPlayerController::PresentMenu(EBackyardMenuPage Page, TSharedRef<SWidget> Content,
    TSharedPtr<SWidget> InitialFocus)
{
    if (UGameViewportClient* Viewport = GetWorld()->GetGameViewport())
    {
        MenuPage = Page;
        Menu = Content;
        Viewport->AddViewportWidgetContent(Content, 10);
        FInputModeGameAndUI InputMode;
        InputMode.SetHideCursorDuringCapture(false);
        if (InitialFocus.IsValid())
        {
            InputMode.SetWidgetToFocus(InitialFocus);
        }
        SetInputMode(InputMode);
        bShowMouseCursor = Page != EBackyardMenuPage::Studio;
    }
}

void ABackyardPlayerController::ShowStudioSplash()
{
    TSharedRef<SWidget> Logo = StudioLogo
        ? StaticCastSharedRef<SWidget>(SNew(SImage).Image(&StudioLogoBrush))
        : StaticCastSharedRef<SWidget>(SNew(STextBlock)
            .Text(FText::FromString(TEXT("GRITTY STUDIOS")))
            .Font(FCoreStyle::GetDefaultFontStyle("Bold", 52))
            .ColorAndOpacity(Paper));

    PresentMenu(EBackyardMenuPage::Studio,
        SNew(SOverlay)
        + SOverlay::Slot()
        [
            SNew(SColorBlock).Color(Ink)
        ]
        + SOverlay::Slot()
        [
            ScaleToScreen(SNew(SOverlay)
                + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
                [
                    Logo
                ])
        ]);
    if (MenuPage == EBackyardMenuPage::Studio)
    {
        GetWorldTimerManager().SetTimer(StudioSplashTimer, this,
            &ThisClass::AdvanceStudioSplash, 2.2f, false);
    }
}

void ABackyardPlayerController::AdvanceStudioSplash()
{
    if (MenuPage == EBackyardMenuPage::Studio)
    {
        ShowContentWarning();
    }
}

void ABackyardPlayerController::ShowContentWarning()
{
    HideMenu();
    const TSharedRef<SButton> Continue = MenuAction(TEXT("Continue"),
        FOnClicked::CreateUObject(this, &ThisClass::AcknowledgeWarning), true);
    PresentMenu(EBackyardMenuPage::Warning,
        SNew(SOverlay)
        + SOverlay::Slot()
        [
            SNew(SColorBlock).Color(Ink)
        ]
        + SOverlay::Slot()
        [
            ScaleToScreen(SNew(SOverlay)
                + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
                [
                    SNew(SBox).WidthOverride(560)
                    [
                        SNew(SVerticalBox)
                        + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)
                        [
                            SNew(SColorBlock).Color(Accent).Size(FVector2D(64, 4))
                        ]
                        + SVerticalBox::Slot().AutoHeight().Padding(0, 20, 0, 10)
                        [
                            SNew(STextBlock).Text(FText::FromString(TEXT("CONTENT WARNING")))
                            .Font(FCoreStyle::GetDefaultFontStyle("Bold", 38)).ColorAndOpacity(Paper)
                        ]
                        + SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 32)
                        [
                            SNew(STextBlock)
                            .Text(FText::FromString(TEXT("Backyard Beatdown contains depictions of violence and may contain strong language.")))
                            .Font(FCoreStyle::GetDefaultFontStyle("Regular", 20))
                            .ColorAndOpacity(Paper)
                            .WrapTextAt(540)
                        ]
                        + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)
                        [
                            SNew(SBox).WidthOverride(192)[Continue]
                        ]
                    ]
                ])
        ], Continue);
}

FReply ABackyardPlayerController::AcknowledgeWarning()
{
    if (UGameInstance* GI = GetGameInstance())
    {
        if (UBackyardStartupState* StartupState = GI->GetSubsystem<UBackyardStartupState>())
        {
            StartupState->bWarningAcknowledged = true;
        }
    }
    ShowTitleMenu();
    return FReply::Handled();
}

void ABackyardPlayerController::ShowTitleMenu(bool bJoin)
{
    HideMenu();
    const TSharedRef<SVerticalBox> Items = SNew(SVerticalBox);
    TSharedPtr<SWidget> FirstFocus;
    if (bJoin)
    {
        Items->AddSlot().AutoHeight().Padding(0, 0, 0, 10)
        [
            SNew(STextBlock).Text(FText::FromString(TEXT("JOIN MATCH")))
            .Font(FCoreStyle::GetDefaultFontStyle("Bold", 26)).ColorAndOpacity(Paper)
        ];
        Items->AddSlot().AutoHeight().Padding(0, 0, 0, 5)
        [
            SNew(STextBlock).Text(FText::FromString(TEXT("Host IP address")))
            .Font(FCoreStyle::GetDefaultFontStyle("Regular", 15)).ColorAndOpacity(Paper)
        ];
        Items->AddSlot().AutoHeight().Padding(0, 0, 0, 10)
        [
            SAssignNew(Address, SEditableTextBox).Text(FText::FromString(TEXT("127.0.0.1")))
            .Font(FCoreStyle::GetDefaultFontStyle("Regular", 18))
        ];
        Items->AddSlot().AutoHeight().Padding(0, 0, 0, 7)
        [
            MenuAction(TEXT("Connect"), FOnClicked::CreateUObject(this, &ThisClass::JoinMatch), true)
        ];
        Items->AddSlot().AutoHeight()
        [
            MenuAction(TEXT("Back"), FOnClicked::CreateUObject(this, &ThisClass::BackToTitle))
        ];
        FirstFocus = Address;
    }
    else
    {
        const TSharedRef<SButton> Practice = MenuAction(TEXT("Solo Practice"),
            FOnClicked::CreateUObject(this, &ThisClass::StartSoloPractice), true);
        FirstFocus = Practice;
        Items->AddSlot().AutoHeight().Padding(0, 0, 0, 7)[Practice];
        Items->AddSlot().AutoHeight().Padding(0, 0, 0, 7)
        [
            MenuAction(TEXT("Host Match"), FOnClicked::CreateUObject(this, &ThisClass::HostMatch))
        ];
        Items->AddSlot().AutoHeight().Padding(0, 0, 0, 7)
        [
            MenuAction(TEXT("Join Match"), FOnClicked::CreateUObject(this, &ThisClass::OpenJoinMenu))
        ];
        Items->AddSlot().AutoHeight()
        [
            MenuAction(TEXT("Quit Game"), FOnClicked::CreateUObject(this, &ThisClass::QuitGame))
        ];
        Items->AddSlot().AutoHeight().Padding(0, 8, 0, 0)
        [
            SAssignNew(PracticeError, STextBlock)
            .Text(FText::FromString(TEXT("Could not start practice. Try again.")))
            .ColorAndOpacity(Accent)
            .Visibility(EVisibility::Collapsed)
        ];
    }

    PresentMenu(bJoin ? EBackyardMenuPage::Join : EBackyardMenuPage::Title,
        SNew(SOverlay)
        + SOverlay::Slot()[SNew(STitleScrim)]
        + SOverlay::Slot()
        [
            ScaleToScreen(SNew(SOverlay)
                + SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Center).Padding(82, 0, 0, 0)
                [
                    SNew(SBox).WidthOverride(421)
                    [
                        SNew(SVerticalBox)
                        + SVerticalBox::Slot().AutoHeight()
                        [
                            SNew(STextBlock).Text(FText::FromString(TEXT("BACKYARD")))
                            .Font(FCoreStyle::GetDefaultFontStyle("Bold", 60)).ColorAndOpacity(Paper)
                        ]
                        + SVerticalBox::Slot().AutoHeight().Padding(0, -9, 0, 0)
                        [
                            SNew(STextBlock).Text(FText::FromString(TEXT("BEATDOWN")))
                            .Font(FCoreStyle::GetDefaultFontStyle("Bold", 60)).ColorAndOpacity(Accent)
                        ]
                        + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left).Padding(0, 14, 0, 29)
                        [
                            SNew(SColorBlock).Color(Accent).Size(FVector2D(55, 3))
                        ]
                        + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)
                        [
                            SNew(SBox).WidthOverride(325)
                            [
                                Items
                            ]
                        ]
                    ]
                ])
        ], FirstFocus);
}

FReply ABackyardPlayerController::OpenJoinMenu()
{
    ShowTitleMenu(true);
    return FReply::Handled();
}

FReply ABackyardPlayerController::BackToTitle()
{
    ShowTitleMenu();
    return FReply::Handled();
}

FReply ABackyardPlayerController::QuitGame()
{
    UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
    return FReply::Handled();
}
