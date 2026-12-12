#include "BackyardPlayer.h"

#include "Presentation/BackyardFighterAnimInstance.h"
#include "Animation/AnimationAsset.h"
#include "BackyardCatalog.h"
#include "BackyardComboSettings.h"
#include "BackyardFighter.h"
#include "BackyardMatch.h"
#include "BackyardSelectionStage.h"
#include "Components/InputComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameMapsSettings.h"
#include "Interfaces/IPv4/IPv4Address.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "Styling/CoreStyle.h"
#include "TimerManager.h"
#include "UnrealClient.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
    const FLinearColor Gold(0.98f, 0.69f, 0.35f);
    const FLinearColor Teal(0.34f, 0.79f, 0.73f);
    const FLinearColor Ivory(0.95f, 0.90f, 0.82f);
}

void ABackyardCamera::TriggerImpactShake(bool bBlocked, bool bHeavy)
{
    ShakeDuration = bBlocked ? 0.12f : (bHeavy ? 0.24f : 0.16f);
    ShakeTimeRemaining = ShakeDuration;
    ShakeIntensity = bBlocked ? 3.5f : (bHeavy ? 9.5f : 5.0f);
}

void ABackyardCamera::UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime)
{
    const ABackyardPlayerController* Player = Cast<ABackyardPlayerController>(PCOwner);
    if (const ABackyardSelectionStage* Stage = Player ? Player->GetSelectionStage() : nullptr)
    {
        Stage->GetView(OutVT.POV);
        return;
    }

    const ABackyardFighter* Fighter = Cast<ABackyardFighter>(OutVT.Target);
    if (!Fighter)
    {
        Super::UpdateViewTarget(OutVT, DeltaTime);
        return;
    }

    const FVector Position = Fighter->GetActorLocation();
    const ABackyardFighter* Opponent = Fighter->GetOpponent();
    const bool bTitle = Player && Player->IsTitleScreenVisible();
    const FVector PairCenter = bTitle ? FVector(-410, 0, Position.Z) : Opponent
        ? (Position + Opponent->GetActorLocation()) * 0.5
        : FVector(0, 0, Position.Z);
    const double Spread = Opponent ? FVector::Dist2D(Position, Opponent->GetActorLocation()) : 270;
    const bool bPark = GetWorld()->GetMapName().EndsWith(TEXT("TrailerPark"));
    const float Distance = bTitle ? 660.0f : FMath::Clamp(450 + Spread * 0.48, 520.0, 1450.0);

    if (!bCameraInitialized)
    {
        Focus = PairCenter;
        Pullback = Distance;
        bCameraInitialized = true;
    }
    Focus = FMath::VInterpTo(Focus, PairCenter, DeltaTime, 7);
    Pullback = FMath::FInterpTo(Pullback, Distance, DeltaTime, 5);

    // Keep the park skyline in view at close range while preserving the shared side-on camera.
    const float Depth = bPark ? FMath::Max(Pullback, 637.f) : Pullback;
    OutVT.POV.Location = Focus + FVector(0, Depth, Depth * (bPark ? .215 : .36));
    if (ShakeTimeRemaining > 0.0f && ShakeDuration > KINDA_SMALL_NUMBER)
    {
        ShakeTimeRemaining = FMath::Max(0.0f, ShakeTimeRemaining - DeltaTime);
        const float Decay = ShakeTimeRemaining / ShakeDuration;
        const float T = (ShakeDuration - ShakeTimeRemaining) * 58.0f;
        OutVT.POV.Location += FVector(FMath::Sin(T) * ShakeIntensity * Decay, 0.0f,
            FMath::Cos(T * 1.4f) * ShakeIntensity * 0.65f * Decay);
    }
    OutVT.POV.Rotation = (Focus + FVector(0, 0, bPark ? 17 : -20) - OutVT.POV.Location).Rotation();
    OutVT.POV.FOV = 57;
    OutVT.POV.bConstrainAspectRatio = false;
    OutVT.POV.PostProcessBlendWeight = 0;
}

void ABackyardHUD::DrawHUD()
{
    Super::DrawHUD();
    const ABackyardPlayerController* Player = Cast<ABackyardPlayerController>(GetOwningPlayerController());
    const ABackyardFighter* Self = Player ? Cast<ABackyardFighter>(Player->GetPawn()) : nullptr;
    const ABackyardGameState* Match = GetWorld()->GetGameState<ABackyardGameState>();
    if (!Canvas || !Player || Player->IsMenuVisible() || !Match || !Self)
    {
        return;
    }

    const float Scale = FMath::Clamp(Canvas->ClipX / 1280.0f, 0.55f, 1.8f);
    const float Mid = Canvas->ClipX * 0.5f;
    const float Top = 24 * Scale;
    const float BarWidth = 290 * Scale;
    const float BarHeight = 12 * Scale;
    const float BarLeft = Mid - 67 * Scale - BarWidth;
    const float BarRight = Mid + 67 * Scale;
    UFont* Font = GEngine->GetMediumFont();
    const FLinearColor Panel(0.019f, 0.031f, 0.029f, 0.89f);

    const auto CenterText = [this, Font](const FString& Text, float Center, float Y,
        float TextScale, const FLinearColor& Color)
    {
        float W, H;
        GetTextSize(Text, W, H, Font, TextScale);
        DrawText(Text, Color, Center - W * 0.5f, Y, Font, TextScale);
    };

    const auto DrawFighter = [&](int32 Slot, float X, const FLinearColor& Color)
    {
        const ABackyardFighter* Fighter = Match->FindFighter(Slot);
        DrawRect(Panel, X - 12 * Scale, Top, BarWidth + 24 * Scale, 63 * Scale);
        const FString Label = Fighter
            ? FString(BackyardCatalog::FighterNames[Fighter->GetFighterIndex()]) +
                (Slot == Self->GetSlot() ? TEXT("  (YOU)") : (Match->IsSoloPractice() ? TEXT("  (CPU)") : TEXT("")))
            : TEXT("OPEN SLOT");
        DrawText(Label, Color, X, Top + 7 * Scale, Font, Scale);
        FString Status;
        if (Fighter)
        {
            switch (Fighter->GetAction().Action)
            {
                case EBackyardAction::BlockRecoil: Status = TEXT("BLOCK"); break;
                case EBackyardAction::Dodge: Status = TEXT("DODGE"); break;
                case EBackyardAction::HeavyHitStun: Status = TEXT("STAGGER"); break;
                case EBackyardAction::Knockdown: Status = TEXT("DOWN"); break;
                case EBackyardAction::GetUp: Status = TEXT("GET UP"); break;
                default:
                    if (Fighter->IsGuarding()) { Status = TEXT("GUARD"); }
                    else if (Fighter->IsCrouching()) { Status = TEXT("CROUCH"); }
                    else if (Fighter->IsSprinting()) { Status = TEXT("RUN"); }
                    break;
            }
            const FBackyardComboFeedback& Combo = Fighter->GetComboFeedback();
            if (Combo.VisibleUntil > Match->GetServerWorldTimeSeconds())
            {
                FString Feedback;
                switch (Combo.Break)
                {
                    case EBackyardComboBreak::Blocked: Feedback = TEXT("COMBO STOPPED  /  BLOCKED"); break;
                    case EBackyardComboBreak::Missed: Feedback = TEXT("COMBO STOPPED  /  MISS"); break;
                    case EBackyardComboBreak::Dodged: Feedback = TEXT("COMBO STOPPED  /  DODGED"); break;
                    case EBackyardComboBreak::Interrupted: Feedback = TEXT("COMBO STOPPED  /  INTERRUPTED"); break;
                    case EBackyardComboBreak::TooLate: Feedback = TEXT("COMBO STOPPED  /  TOO LATE"); break;
                    default: Feedback = FString::Printf(TEXT("%d HIT COMBO"), Combo.Hits); break;
                }
                DrawRect(Panel, X - 12 * Scale, Top + 67 * Scale, BarWidth + 24 * Scale, 24 * Scale);
                CenterText(Feedback, X + BarWidth * 0.5f, Top + 70 * Scale, 0.95f * Scale,
                    Combo.Break == EBackyardComboBreak::None ? Color : Ivory);
            }
        }
        if (!Status.IsEmpty())
        {
            CenterText(Status, X + BarWidth - 32 * Scale, Top + 7 * Scale, 0.75f * Scale, Ivory);
        }
        DrawRect(FLinearColor(0.13f, 0.17f, 0.15f), X, Top + 37 * Scale, BarWidth, BarHeight);
        if (Fighter && Fighter->GetHealth() > 0)
        {
            const float Filled = BarWidth * Fighter->GetHealth() / ABackyardFighter::MaxHealth;
            DrawRect(Color, Slot == 0 ? X + BarWidth - Filled : X, Top + 37 * Scale, Filled, BarHeight);
        }
    };
    DrawFighter(0, BarLeft, Gold);
    DrawFighter(1, BarRight, Teal);

    const FBackyardRound& Round = Match->GetRound();
    const int32 Seconds = FMath::Max(0, FMath::CeilToInt(Round.EndsAt - Match->GetServerWorldTimeSeconds()));
    DrawRect(Panel, Mid - 45 * Scale, Top, 90 * Scale, 63 * Scale);
    const FString Clock = Match->GetPhase() == EBackyardPhase::Fight ? FString::FromInt(Seconds) : TEXT("--");
    CenterText(Clock, Mid, Top + 3 * Scale, 1.65f * Scale, Ivory);
    CenterText(FString::Printf(TEXT("ROUND %d"), FMath::Max(1, Round.Number)),
        Mid, Top + 38 * Scale, 0.61f * Scale, Ivory);

    FString Prompt;
    switch (Match->GetPhase())
    {
        case EBackyardPhase::Waiting: Prompt = TEXT("Waiting for opponent to lock in"); break;
        case EBackyardPhase::Countdown: Prompt = FString::FromInt(FMath::Clamp(Seconds, 1, 3)); break;
        case EBackyardPhase::Result:
            Prompt = Round.Winner == INDEX_NONE ? TEXT("Draw")
                : (Round.Winner == Self->GetSlot() ? TEXT("Round won") : TEXT("Round lost"));
            break;
        case EBackyardPhase::Fight:
            if (Seconds == 60)
            {
                Prompt = TEXT("FIGHT");
            }
            break;
    }
    if (!Prompt.IsEmpty())
    {
        float W, H;
        const bool bRoundStart = Match->GetPhase() == EBackyardPhase::Countdown || Match->IsFightActive();
        if (bRoundStart)
        {
            const float Y = Canvas->ClipY * 0.205f;
            const float Width = (Match->IsFightActive() ? 196.0f : 86.0f) * Scale;
            const float PromptScale = 3.2f * Scale;
            GetTextSize(Prompt, W, H, Font, PromptScale);
            DrawRect(Panel, Mid - Width * 0.5f, Y - 32 * Scale, Width, 64 * Scale);
            CenterText(Prompt, Mid, Y - H * 0.5f, PromptScale, Gold);
        }
        else
        {
            const float PromptScale = 1.65f * Scale;
            GetTextSize(Prompt, W, H, Font, PromptScale);
            const float Y = Canvas->ClipY * 0.28f;
            DrawRect(Panel, Mid - W * 0.5f - 22 * Scale, Y - 6 * Scale, W + 44 * Scale, H + 12 * Scale);
            CenterText(Prompt, Mid, Y, PromptScale, Ivory);
        }
    }
    const float Bottom = Canvas->ClipY - 41 * Scale;
    DrawRect(Panel, Mid - 490 * Scale, Bottom - 4 * Scale, 980 * Scale, 31 * Scale);
    CenterText(TEXT("WASD Move   Alt/E/2xTap Run   Ctrl/C Crouch   Shift Guard   Space Dodge   J/K/L Attack   Esc Menu"),
        Mid, Bottom, 0.80f * Scale, Ivory);
    if (Self->IsCounterReady())
    {
        CenterText(TEXT("COUNTER   J / X"), Mid, Bottom - 31 * Scale, 1.05f * Scale, Gold);
    }
}

ABackyardPlayerController::ABackyardPlayerController()
{
    PlayerCameraManagerClass = ABackyardCamera::StaticClass();
    InitializeStudioLogo();
}

void ABackyardPlayerController::BeginPlay()
{
    Super::BeginPlay();
    if (!IsLocalController())
    {
        return;
    }
#if !UE_BUILD_SHIPPING
    bSmokeTest = FParse::Param(FCommandLine::Get(), TEXT("BackyardSmoke"));
    bPracticeSmokeTest = FParse::Param(FCommandLine::Get(), TEXT("BackyardPracticeSmoke"));
    bComboSmokeTest = FParse::Param(FCommandLine::Get(), TEXT("BackyardComboSmoke"));
    bGuardSmokeTest = FParse::Param(FCommandLine::Get(), TEXT("BackyardGuardSmoke"));
#endif
    if (GetNetMode() == NM_ListenServer || GetNetMode() == NM_Client)
    {
        ShowSelection(EBackyardSelectionFlow::Online);
    }
    else if (GetNetMode() == NM_Standalone && GetWorld()->WorldType != EWorldType::PIE)
    {
        if (const ABackyardGameMode* GameMode = GetWorld()->GetAuthGameMode<ABackyardGameMode>();
            GameMode && GameMode->IsSoloPracticeRequested())
        {
            return;
        }
        const UGameInstance* GI = GetGameInstance();
        const UBackyardStartupState* StartupState = GI ? GI->GetSubsystem<UBackyardStartupState>() : nullptr;
        if (StartupState && StartupState->bWarningAcknowledged)
        {
            ShowTitleMenu();
        }
        else
        {
            ShowStudioSplash();
        }
    }
}

void ABackyardPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    HideMenu();
    Super::EndPlay(EndPlayReason);
}

void ABackyardPlayerController::SetupInputComponent()
{
    Super::SetupInputComponent();
    InputComponent->BindAction("Menu", IE_Pressed, this, &ABackyardPlayerController::ToggleMenu)
        .bExecuteWhenPaused = true;
    InputComponent->BindAction("StudioAdvance", IE_Pressed, this, &ABackyardPlayerController::AdvanceStudioSplash);
}

void ABackyardPlayerController::FlushPressedKeys()
{
    Super::FlushPressedKeys();
    if (IsLocalController())
    {
        if (ABackyardFighter* Fighter = Cast<ABackyardFighter>(GetPawn()))
        {
            Fighter->GuardUp();
            Fighter->SprintUp();
            Fighter->CrouchUp();
        }
    }
}

void ABackyardPlayerController::ToggleMenu()
{
    switch (MenuPage)
    {
        case EBackyardMenuPage::Studio: AdvanceStudioSplash(); return;
        case EBackyardMenuPage::Join: ShowTitleMenu(); return;
        case EBackyardMenuPage::Selection: BackFromSelection(); return;
        case EBackyardMenuPage::Pause: HideMenu(); return;
        case EBackyardMenuPage::Warning:
        case EBackyardMenuPage::Title: return;
        case EBackyardMenuPage::Closed: break;
    }

    const ABackyardGameState* Match = GetWorld()->GetGameState<ABackyardGameState>();
    if (GetNetMode() == NM_Standalone && (!Match || !Match->IsSoloPractice()))
    {
        ShowTitleMenu();
    }
    else
    {
        ShowPauseMenu();
    }
}

void ABackyardPlayerController::ShowPauseMenu()
{
    const ABackyardGameState* Match = GetWorld()->GetGameState<ABackyardGameState>();
    const bool bPracticing = Match && Match->IsSoloPractice();
    ABackyardFighter* Fighter = Cast<ABackyardFighter>(GetPawn());
    if (Fighter)
    {
        Fighter->GuardUp();
        Fighter->SprintUp();
        Fighter->CrouchUp();
    }

    TSharedRef<SVerticalBox> Options = SNew(SVerticalBox);
    Options->AddSlot().AutoHeight().Padding(0, 0, 0, 15)
    [
        SNew(STextBlock).Text(FText::FromString(TEXT("BACKYARD BEATDOWN")))
        .Font(FCoreStyle::GetDefaultFontStyle("Bold", 26)).ColorAndOpacity(Ivory)
    ];
    if (ABackyardPracticeOpponent* Partner = GetPracticePartner())
    {
        Options->AddSlot().AutoHeight().Padding(0, 0, 0, 5)
        [
            SNew(STextBlock).Text(FText::FromString(TEXT("Practice partner"))).ColorAndOpacity(Ivory)
        ];
        TSharedRef<SHorizontalBox> Modes = SNew(SHorizontalBox);
        const TWeakObjectPtr<ABackyardPracticeOpponent> WeakPartner(Partner);
        const auto AddMode = [&](const TCHAR* Label, EBackyardPracticeBehavior Behavior)
        {
            Modes->AddSlot().FillWidth(1.0f).Padding(0, 0, 5, 0)
            [
                SNew(SButton).Text(FText::FromString(Label))
                .HAlign(HAlign_Center)
                .IsEnabled_Lambda([WeakPartner, Behavior]()
                {
                    return WeakPartner.IsValid() && WeakPartner->GetBehavior() != Behavior;
                })
                .OnClicked(FOnClicked::CreateUObject(this, &ThisClass::SetPracticeBehavior, Behavior))
            ];
        };
        AddMode(TEXT("Sparring"), EBackyardPracticeBehavior::Sparring);
        AddMode(TEXT("Stand still"), EBackyardPracticeBehavior::Stationary);
        AddMode(TEXT("Guard"), EBackyardPracticeBehavior::Guarding);
        Options->AddSlot().AutoHeight().Padding(0, 0, 0, 13)[Modes];
    }
    if (Fighter && Fighter->HasComboRoutes())
    {
        const UBackyardComboSettings* Combos = GetDefault<UBackyardComboSettings>();
        Options->AddSlot().AutoHeight().Padding(0, 4, 0, 6)
        [
            SNew(STextBlock).Text(FText::FromString(FString(BackyardCatalog::FighterNames[Fighter->GetFighterIndex()]) +
                TEXT("  /  ") + BackyardCatalog::Styles[Fighter->GetFighterIndex()].Name))
            .Font(FCoreStyle::GetDefaultFontStyle("Bold", 15)).ColorAndOpacity(Ivory)
        ];
        for (const FBackyardComboLink& Link : Combos->Links)
        {
            const int32 Index = Fighter->GetFighterIndex();
            if (!Link.Supports(Index) || Combos->GetRequiredHitStun(Link.Step, Index) > 0) continue;
            Options->AddSlot().AutoHeight().Padding(0, 2)
            [
                SNew(STextBlock).Text(FText::FromString(Link.Label + TEXT("    ") + Combos->DescribeInputs(Link)))
                .ColorAndOpacity(Ivory)
            ];
        }
        Options->AddSlot().AutoHeight().Padding(0, 4, 0, 12)
        [
            SNew(STextBlock).Text(FText::FromString(TEXT("Tap follow-ups quickly. Xbox  J = X, K = Y, L = B.")))
            .ColorAndOpacity(Ivory)
        ];
    }

    TSharedPtr<SButton> Resume;
    Options->AddSlot().AutoHeight().Padding(0, 6)
    [
        SAssignNew(Resume, SButton).Text(FText::FromString(TEXT("Resume")))
        .OnClicked(FOnClicked::CreateUObject(this, &ThisClass::CloseMenu))
    ];
    Options->AddSlot().AutoHeight().Padding(0, 6)
    [
        SNew(SButton).Text(FText::FromString(bPracticing ? TEXT("Leave practice") : TEXT("Leave match")))
        .OnClicked(FOnClicked::CreateUObject(this, &ThisClass::LeaveMatch))
    ];

    TSharedRef<SWidget> Overlay = SNew(SOverlay)
        + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
        [
            SNew(SBorder)
            .BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
            .BorderBackgroundColor(FLinearColor(0.025f, 0.045f, 0.041f, 0.96f))
            .Padding(FMargin(26))
            [
                SNew(SBox).MinDesiredWidth(360)
                [
                    Options
                ]
            ]
        ];
    PresentMenu(EBackyardMenuPage::Pause, Overlay, Resume);
    if (IsMenuVisible() && bPracticing && !UGameplayStatics::IsGamePaused(this))
    {
        bPausedForPracticeMenu = SetPause(true);
    }
}

ABackyardPracticeOpponent* ABackyardPlayerController::GetPracticePartner() const
{
    const ABackyardFighter* Fighter = Cast<ABackyardFighter>(GetPawn());
    const ABackyardFighter* Opponent = Fighter ? Fighter->GetOpponent() : nullptr;
    return Opponent ? Cast<ABackyardPracticeOpponent>(Opponent->GetController()) : nullptr;
}

FReply ABackyardPlayerController::SetPracticeBehavior(EBackyardPracticeBehavior Behavior)
{
    if (ABackyardPracticeOpponent* Partner = GetPracticePartner())
    {
        Partner->SetBehavior(Behavior);
    }
    return FReply::Handled();
}

void ABackyardPlayerController::HideMenu()
{
    if (!Menu.IsValid())
    {
        return;
    }
    if (UWorld* World = GetWorld())
    {
        World->GetTimerManager().ClearTimer(StudioSplashTimer);
        if (UGameViewportClient* Viewport = World->GetGameViewport())
        {
            Viewport->RemoveViewportWidgetContent(Menu.ToSharedRef());
        }
    }
    Menu.Reset();
    if (SelectionStage)
    {
        SelectionStage->Destroy();
        SelectionStage = nullptr;
    }
    MenuPage = EBackyardMenuPage::Closed;
    Address.Reset();
    PracticeError.Reset();
    if (bPausedForPracticeMenu)
    {
        SetPause(false);
        bPausedForPracticeMenu = false;
    }
    SetInputMode(FInputModeGameOnly());
    bShowMouseCursor = false;
}

FReply ABackyardPlayerController::StartSoloPractice()
{
    ShowSelection(EBackyardSelectionFlow::Solo);
    return FReply::Handled();
}

FReply ABackyardPlayerController::ConfirmSelection()
{
    if (SelectionFlow == EBackyardSelectionFlow::Online)
    {
        ServerConfirmFighter(SelectedFighter);
        return FReply::Handled();
    }

    const FName Arena(BackyardCatalog::ArenaPaths[SelectedArena]);
    if (SelectionFlow == EBackyardSelectionFlow::Host)
    {
        HideMenu();
        UGameplayStatics::OpenLevel(this, Arena, true, TEXT("listen"));
        return FReply::Handled();
    }

    if (GetWorld()->GetOutermost()->GetFName() != Arena && GetWorld()->WorldType != EWorldType::PIE)
    {
        const FString Options = FString::Printf(TEXT("Practice?Fighter=%d?Partner=%d"), SelectedFighter, SelectedPartner);
        HideMenu();
        UGameplayStatics::OpenLevel(this, Arena, true, Options);
        return FReply::Handled();
    }

    ABackyardGameMode* GameMode = GetWorld()->GetAuthGameMode<ABackyardGameMode>();
    if (GameMode && GameMode->StartSoloPractice(this, SelectedFighter, SelectedPartner))
    {
        HideMenu();
    }
    else if (PracticeError.IsValid())
    {
        PracticeError->SetVisibility(EVisibility::Visible);
    }
    return FReply::Handled();
}

void ABackyardPlayerController::ServerConfirmFighter_Implementation(int32 Index)
{
    ABackyardGameMode* GameMode = GetWorld()->GetAuthGameMode<ABackyardGameMode>();
    if (GameMode && GameMode->ConfirmFighter(this, Index))
    {
        ClientFighterConfirmed();
    }
}

void ABackyardPlayerController::ClientFighterConfirmed_Implementation()
{
    if (MenuPage == EBackyardMenuPage::Selection)
    {
        HideMenu();
    }
}

FReply ABackyardPlayerController::BackFromSelection()
{
    if (SelectionFlow == EBackyardSelectionFlow::Online)
    {
        return LeaveMatch();
    }
    ShowTitleMenu();
    return FReply::Handled();
}

FReply ABackyardPlayerController::HostMatch()
{
    ShowSelection(EBackyardSelectionFlow::Host);
    return FReply::Handled();
}

FReply ABackyardPlayerController::JoinMatch()
{
    if (!Address.IsValid())
    {
        return FReply::Handled();
    }
    const FString Endpoint = Address->GetText().ToString().TrimStartAndEnd();
    FString IP = Endpoint;
    FString Port;
    if (Endpoint.Split(TEXT(":"), &IP, &Port) &&
        (Port.IsEmpty() || !Port.IsNumeric() || FCString::Atoi(*Port) < 1 || FCString::Atoi(*Port) > 65535))
    {
        Address->SetError(FText::FromString(TEXT("Use a port from 1 to 65535.")));
        return FReply::Handled();
    }
    FIPv4Address ParsedIP;
    if (!FIPv4Address::Parse(IP, ParsedIP))
    {
        Address->SetError(FText::FromString(TEXT("Enter an IPv4 address, such as 127.0.0.1.")));
        return FReply::Handled();
    }
    HideMenu();
    ClientTravel(Endpoint, TRAVEL_Absolute);
    return FReply::Handled();
}

FReply ABackyardPlayerController::LeaveMatch()
{
    HideMenu();
    UGameplayStatics::OpenLevel(this,
        FName(FPackageName::ObjectPathToPackageName(UGameMapsSettings::GetGameDefaultMap())));
    return FReply::Handled();
}

FReply ABackyardPlayerController::CloseMenu()
{
    HideMenu();
    return FReply::Handled();
}

#if !UE_BUILD_SHIPPING
void ABackyardPlayerController::PlayerTick(float DeltaTime)
{
    Super::PlayerTick(DeltaTime);
    if (bSmokeTest)
    {
        if (bComboSmokeTest)
        {
            TickComboMatchSmoke();
        }
        else
        {
            TickSmokeTest();
        }
    }
    else if (bPracticeSmokeTest)
    {
        TickPracticeSmokeTest();
    }
}

void ABackyardPlayerController::TickPracticeSmokeTest()
{
    ABackyardFighter* Self = Cast<ABackyardFighter>(GetPawn());
    const ABackyardGameState* Match = GetWorld()->GetGameState<ABackyardGameState>();
    if (!Self || !Match)
    {
        return;
    }
    const bool bMotion = FParse::Param(FCommandLine::Get(), TEXT("BackyardMotionSmoke"));
    const bool bRosterSmoke = bMotion || FParse::Param(FCommandLine::Get(), TEXT("BackyardRosterSmoke"));
    const bool bParkSmoke = FParse::Param(FCommandLine::Get(), TEXT("BackyardParkSmoke"));
    int32 SmokeFighter = 0;
    int32 SmokePartner = 1;
    if (bMotion)
    {
        FParse::Value(FCommandLine::Get(), TEXT("PackPlayer="), SmokeFighter);
        FParse::Value(FCommandLine::Get(), TEXT("PackOpponent="), SmokePartner);
        SmokeFighter = FMath::Clamp(SmokeFighter, 0, BackyardCatalog::FighterCount - 1);
        SmokePartner = FMath::Clamp(SmokePartner, 0, BackyardCatalog::FighterCount - 1);
    }
    if (!Match->IsSoloPractice())
    {
        if (MenuPage == EBackyardMenuPage::Studio && StudioLogo)
        {
            bPracticeSmokeSawLogo = true;
        }
        else if (MenuPage == EBackyardMenuPage::Warning && bPracticeSmokeSawLogo)
        {
            bPracticeSmokeSawWarning = true;
            AcknowledgeWarning();
        }
        else if (MenuPage == EBackyardMenuPage::Title && bPracticeSmokeSawWarning)
        {
            OpenJoinMenu();
            const bool bJoinOpened = MenuPage == EBackyardMenuPage::Join && Address.IsValid();
            BackToTitle();
            if (!bJoinOpened || MenuPage != EBackyardMenuPage::Title)
            {
                return;
            }
            UE_LOG(LogTemp, Display, TEXT("BACKYARD_STARTUP_OK Logo Warning Title Join Back"));
            StartSoloPractice();
            if (MenuPage != EBackyardMenuPage::Selection)
            {
                return;
            }
            if (bRosterSmoke)
            {
                SmokeStepAt = GetWorld()->GetTimeSeconds();
                return;
            }
            ChooseRosterFighter(bGuardSmokeTest ? 0 : 2);
            SetSelectionSlot(true);
            ChooseRosterFighter(bGuardSmokeTest ? 2 : 3);
            SetSelectionSlot(false);
            if (FParse::Param(FCommandLine::Get(), TEXT("BackyardPracticeWarehouse")))
            {
                ChooseArena(1);
            }
            PracticeStartPosition = Self->GetActorLocation();
            ConfirmSelection();
        }
        else if (MenuPage == EBackyardMenuPage::Selection && bRosterSmoke)
        {
            const double Elapsed = GetWorld()->GetTimeSeconds() - SmokeStepAt;
            if (SmokeStep == 0 && Elapsed > 1.4)
            {
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("RosterSelect.png"), true, false);
                ++SmokeStep;
            }
            else if (SmokeStep == 1 && Elapsed > 1.8)
            {
                ChooseRosterFighter(SmokeFighter);
                SetSelectionSlot(true);
                ChooseRosterFighter(SmokePartner);
                ChooseArena(bParkSmoke ? 2 : 1);
                ++SmokeStep;
            }
            else if (SmokeStep == 2 && Elapsed > 2.4)
            {
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("RosterPartner.png"), true, false);
                ++SmokeStep;
            }
            else if (SmokeStep == 3 && Elapsed > 2.9)
            {
                ConfirmSelection();
            }
        }
        return;
    }
    ABackyardFighter* Opponent = Self->GetOpponent();
    if (!Opponent || !Cast<ABackyardPracticeOpponent>(Opponent->GetController()))
    {
        return;
    }
    if (bRosterSmoke)
    {
        if (SmokeStep == 0 && Self->GetFighterIndex() == SmokeFighter && Opponent->GetFighterIndex() == SmokePartner &&
            GetWorld()->GetMapName().EndsWith(bParkSmoke ? TEXT("TrailerPark") : TEXT("Warehouse")) && !IsMenuVisible())
        {
            UE_LOG(LogTemp, Display, TEXT("BACKYARD_ROSTER_FLOW_OK %s %s %s"),
                BackyardCatalog::FighterNames[SmokeFighter], BackyardCatalog::FighterNames[SmokePartner],
                *GetWorld()->GetMapName());
            ++SmokeStep;
        }
        if (bMotion && SmokeStep >= 1)
        {
            if (GetPracticePartner()->GetBehavior() != EBackyardPracticeBehavior::Stationary)
            {
                SetPracticeBehavior(EBackyardPracticeBehavior::Stationary);
            }
            if (!Match->IsFightActive()) return;
            const double Now = Match->GetServerWorldTimeSeconds();
            const FVector Delta = Opponent->GetActorLocation() - Self->GetActorLocation();
            const double Age = Now - SmokeStepAt;
            const auto Capture = [&](const TCHAR* Name)
            {
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / Name, true, false);
                UE_LOG(LogTemp, Display, TEXT("Motion %s action=%d target=%d health=%d"), Name,
                    int32(Self->GetAction().Action), int32(Opponent->GetAction().Action), Opponent->GetHealth());
                for (const auto* Fighter : {Self, Opponent})
                {
                    const auto* Mesh = Fighter->GetMesh();
                    if (Mesh->GetMorphTarget(TEXT("Scowl")) > 0.f)
                    {
                        UE_LOG(LogTemp, Display, TEXT("FIGHTER_FACE %s brow=%.2f jaw=%.2f squint=%.2f grimace=%.2f smirk=%.2f"),
                            Name, Mesh->GetMorphTarget(TEXT("Scowl")), Mesh->GetMorphTarget(TEXT("JawDrop")),
                            Mesh->GetMorphTarget(TEXT("Squint")), Mesh->GetMorphTarget(TEXT("Grimace")),
                            Mesh->GetMorphTarget(TEXT("Smirk")));
                    }
                }
                const FTransform Frame = Self->GetActorTransform();
                for (const FName Bone : {FName("pelvis"), FName("hand_l"), FName("hand_r"), FName("foot_l")})
                {
                    UE_LOG(LogTemp, Display, TEXT("Motion %s %s relative to opponent at %.1f"), *Bone.ToString(),
                        *Frame.InverseTransformPosition(Self->GetMesh()->GetSocketLocation(Bone)).ToString(), Delta.Size2D());
                }
                TArray<AActor*> Children;
                Self->GetAllChildActors(Children);
                for (AActor* Child : Children)
                {
                    TInlineComponentArray<USkeletalMeshComponent*> Parts(Child);
                    for (auto* Part : Parts)
                    {
                        const int32 Jaw = Part->GetBoneIndex(TEXT("FACIAL_C_Jaw"));
                        if (Jaw != INDEX_NONE && Part->GetBoneSpaceTransforms().IsValidIndex(Jaw))
                        {
                            UE_LOG(LogTemp, Display, TEXT("Motion jaw %s"), *Part->GetBoneSpaceTransforms()[Jaw].ToString());
                        }
                    }
                }
                ++SmokeStep;
                SmokeStepAt = Now;
            };
            FString Route;
            if (FParse::Value(FCommandLine::Get(), TEXT("StyleRoute="), Route) && Route.Len() == 4)
            {
                if (SmokeStep == 1 && Delta.Size2D() > 102)
                {
                    Self->AddMovementInput(Delta.GetSafeNormal2D());
                    return;
                }
                if (SmokeStep == 1 || (SmokeStep <= 4 && Age > .07 &&
                    (SmokeStep <= 3 || Self->GetComboFeedback().Hits >= 2) &&
                    (SmokeStep == 2 || Self->GetAction().ComboStep != Self->GetComboFeedback().Step)))
                {
                    const TCHAR Key = Route[SmokeStep - 1];
                    if (Key == 'J') Self->LightStrike();
                    if (Key == 'K') Self->HeavyStrike();
                    if (Key == 'L') Self->Kick();
                    ++SmokeStep;
                    SmokeStepAt = Now;
                }
                else if (SmokeStep == 5 && Self->GetComboFeedback().Hits == 4)
                {
                    UE_LOG(LogTemp, Display, TEXT("STYLE_OK %d %s range=%.1f health=%d"),
                        SmokeFighter, *Route, Delta.Size2D(), Opponent->GetHealth());
                    Capture(*FString::Printf(TEXT("Signature%d.png"), SmokeFighter));
                }
                else if (SmokeStep == 6 && Age > .6) FPlatformMisc::RequestExit(false);
                else if (Age > 3.)
                {
                    UE_LOG(LogTemp, Error, TEXT("STYLE_FAILED %s step=%d"), *Route, SmokeStep);
                    FPlatformMisc::RequestExit(false);
                }
                return;
            }
            if (SmokeStep == 1) Capture(TEXT("MotionReady.png"));
            else if (SmokeStep == 2 && Age > .5)
            {
                Self->DodgeDirection(FParse::Param(FCommandLine::Get(), TEXT("BackyardSideStep")) ?
                    EBackyardDodgeDirection::Left : EBackyardDodgeDirection::Back);
                SmokeStepAt = Now;
                ++SmokeStep;
            }
            else if (SmokeStep == 3 && Age > .16) Capture(TEXT("MotionStep.png"));
            else if ((SmokeStep == 4 || SmokeStep == 6 || SmokeStep == 8 || SmokeStep == 10) && Age > .78)
            {
                if (Delta.Size2D() > 112)
                {
                    Self->AddMovementInput(Delta.GetSafeNormal2D());
                    return;
                }
                if (SmokeStep == 4) Self->LightStrike();
                if (SmokeStep == 6) Self->HeavyStrike();
                if (SmokeStep == 8) Self->Kick();
                if (SmokeStep == 10)
                {
                    Self->GuardDown();
                    Opponent->LightStrike();
                }
                SmokeStepAt = Now;
                ++SmokeStep;
            }
            else if (SmokeStep == 5 && Age > .18) Capture(TEXT("MotionJab.png"));
            else if (SmokeStep == 7 && Age > .32) Capture(TEXT("MotionHeavy.png"));
            else if (SmokeStep == 9 && Age > .24) Capture(TEXT("MotionKick.png"));
            else if (SmokeStep == 11 && Self->IsCounterReady())
            {
                Self->LightStrike();
                Self->GuardUp();
                SmokeStepAt = Now;
                ++SmokeStep;
            }
            else if (SmokeStep == 12 && Age > .14) Capture(TEXT("MotionCounter.png"));
            else if (SmokeStep == 13 && Age > .85)
            {
                const bool bTestFall = FParse::Param(FCommandLine::Get(), TEXT("PackFall"));
                if (bTestFall && Delta.Size2D() > 112)
                {
                    Self->AddMovementInput(Delta.GetSafeNormal2D());
                    return;
                }
                if (Opponent->GetHealth() == 30 && Self->GetHealth() == ABackyardFighter::MaxHealth &&
                    Self->GetAction().Action == EBackyardAction::Idle && Opponent->GetAction().Action == EBackyardAction::Idle)
                {
                    UE_LOG(LogTemp, Display, TEXT("BACKYARD_MOTION_OK Dodge Jab Heavy Kick Block Counter Recovery"));
                    if (bTestFall)
                    {
                        Self->HeavyStrike();
                        SmokeStepAt = Now;
                        ++SmokeStep;
                        return;
                    }
                }
                else
                {
                    UE_LOG(LogTemp, Error, TEXT("Motion sequence failed, health=%d"), Opponent->GetHealth());
                }
                FPlatformMisc::RequestExit(false);
            }
            else if (SmokeStep == 14 && Age > 1.12) Capture(TEXT("MotionDown.png"));
            else if (SmokeStep == 15 && Opponent->GetAction().Action == EBackyardAction::GetUp)
                Capture(TEXT("MotionRise.png"));
            else if (SmokeStep == 16 && Opponent->GetAction().Action == EBackyardAction::Idle)
            {
                UE_LOG(LogTemp, Display, TEXT("PACK_RECOVERY_OK"));
                FPlatformMisc::RequestExit(false);
            }
            return;
        }
        if (SmokeStep == 1 && Match->IsFightActive())
        {
            const FVector Delta = Opponent->GetActorLocation() - Self->GetActorLocation();
            if (Delta.SizeSquared2D() > FMath::Square(112.0f))
            {
                Self->AddMovementInput(Delta.GetSafeNormal2D());
            }
            else
            {
                Self->Kick();
                if (Self->GetAction().Action == EBackyardAction::Kick)
                {
                    ++SmokeStep;
                }
            }
        }
        if (SmokeStep == 2 && Opponent->GetHealth() < ABackyardFighter::MaxHealth)
        {
            const FBackyardFighterArt& PlayerArt = Self->GetFighterArt(SmokeFighter);
            const FBackyardFighterArt& OpponentArt = Opponent->GetFighterArt(SmokePartner);
            if (Self->GetMesh()->GetSkeletalMeshAsset() == PlayerArt.Mesh && !Self->GetMesh()->bHiddenInGame &&
                Opponent->GetMesh()->GetSkeletalMeshAsset() == OpponentArt.Mesh && PlayerArt.Locomotion && OpponentArt.Locomotion)
            {
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("RosterMatch.png"), true, false);
                UE_LOG(LogTemp, Display, TEXT("BACKYARD_ROSTER_MATCH_OK Move Kick Hit"));
                ++SmokeStep;
            }
        }
        return;
    }
    if (bGuardSmokeTest)
    {
        TickGuardSmokeTest(*Self, *Opponent);
        return;
    }
    if (bComboSmokeTest)
    {
        ABackyardPracticeOpponent* Partner = GetPracticePartner();
        const EBackyardPracticeBehavior Behavior = SmokeStep == 1 ? EBackyardPracticeBehavior::Guarding
            : EBackyardPracticeBehavior::Stationary;
        if (Partner->GetBehavior() != Behavior)
        {
            Partner->SetBehavior(Behavior);
        }
        if (Match->IsFightActive())
        {
            TickComboScenario(*Self, *Opponent, true, true);
        }
        return;
    }
    const FBackyardRound& Round = Match->GetRound();
    if (Round.Number == 2 && Match->IsFightActive() && SmokeRound == 1 &&
        Self->GetHealth() == ABackyardFighter::MaxHealth && Opponent->GetHealth() == ABackyardFighter::MaxHealth)
    {
        ToggleMenu();
        const bool bPaused = IsMenuVisible() && UGameplayStatics::IsGamePaused(this);
        SetPracticeBehavior(EBackyardPracticeBehavior::Guarding);
        const bool bGuardMode = GetPracticePartner()->GetBehavior() == EBackyardPracticeBehavior::Guarding;
        SetPracticeBehavior(EBackyardPracticeBehavior::Stationary);
        const bool bStaticMode = GetPracticePartner()->GetBehavior() == EBackyardPracticeBehavior::Stationary;
        SetPracticeBehavior(EBackyardPracticeBehavior::Sparring);
        CloseMenu();
        if (bPaused && bGuardMode && bStaticMode && !IsMenuVisible() && !UGameplayStatics::IsGamePaused(this))
        {
            UE_LOG(LogTemp, Display, TEXT("BACKYARD_PRACTICE_OK Rematch=2"));
            SmokeRound = 2;
        }
    }
    if (Round.Number != 1)
    {
        return;
    }
    if (Match->GetPhase() == EBackyardPhase::Result && SmokeStep == 3 &&
        Self->GetHealth() < ABackyardFighter::MaxHealth && Opponent->GetHealth() < ABackyardFighter::MaxHealth)
    {
        SmokeRound = 1;
    }
    if (!Match->IsFightActive())
    {
        return;
    }

    const double Now = Match->GetServerWorldTimeSeconds();
    const FVector Delta = Opponent->GetActorLocation() - Self->GetActorLocation();
    const bool bWithinReach = Delta.SizeSquared2D() <= FMath::Square(115.0f);
    const bool bIdle = Self->GetAction().Action == EBackyardAction::Idle;
    if (!bWithinReach && bIdle)
    {
        Self->AddMovementInput(Delta.GetSafeNormal2D());
    }
    if (SmokeStep == 0 && bWithinReach && FVector::Dist2D(PracticeStartPosition, Self->GetActorLocation()) > 20)
    {
        if (FParse::Param(FCommandLine::Get(), TEXT("BackyardCaptureSmoke")))
        {
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("WarehousePlaytest.png"), true, false);
        }
        Self->GuardDown();
        SmokeStepAt = Now;
        ++SmokeStep;
    }
    else if (SmokeStep == 1 && Now > SmokeStepAt + 1.25)
    {
        Self->GuardUp();
        Self->Dodge();
        if (Self->GetAction().Action == EBackyardAction::Dodge)
        {
            UE_LOG(LogTemp, Display, TEXT("Backyard practice player dodged"));
            ++SmokeStep;
        }
    }
    else if (SmokeStep == 2 && Self->GetHealth() < ABackyardFighter::MaxHealth)
    {
        ++SmokeStep;
    }
    else if (SmokeStep == 3 && bWithinReach && bIdle && !Opponent->IsGuarding())
    {
        Self->HeavyStrike();
    }
}

void ABackyardPlayerController::TickSmokeTest()
{
    ABackyardFighter* Self = Cast<ABackyardFighter>(GetPawn());
    if (Self && Self->GetSlot() != INDEX_NONE && !bSmokeSelected && MenuPage == EBackyardMenuPage::Selection)
    {
        ChooseRosterFighter(2 + Self->GetSlot());
        ConfirmSelection();
        bSmokeSelected = true;
    }
    ABackyardFighter* Opponent = Self ? Self->GetOpponent() : nullptr;
    const ABackyardGameState* Match = GetWorld()->GetGameState<ABackyardGameState>();
    if (!Self || !Opponent || !Match || Self->GetFighterIndex() != 2 + Self->GetSlot() ||
        Opponent->GetFighterIndex() != 2 + Opponent->GetSlot())
    {
        return;
    }

    const FBackyardRound& Round = Match->GetRound();
    if (Round.Number == 2 && Match->IsFightActive() && SmokeRound == 1 &&
        Self->GetHealth() == 100 && Opponent->GetHealth() == 100)
    {
        UE_LOG(LogTemp, Display, TEXT("BACKYARD_SMOKE_OK Slot=%d Rematch=%d"), Self->GetSlot(), Round.Number);
        SmokeRound = 2;
        SmokeStepAt = 0;
    }
    if (Round.Number != 1 || SmokeRound != 0)
    {
        if (Round.Number == 2 && Match->IsFightActive() && SmokeRound == 2)
        {
            TickCounterSmokeTest(*Self, *Opponent);
        }
        return;
    }
    if (Match->GetPhase() == EBackyardPhase::Result && Round.Winner == 0)
    {
        const int32 ExpectedSelf = Self->GetSlot() == 0 ? 88 : 0;
        if (Self->GetHealth() == ExpectedSelf && Opponent->GetHealth() == 88 - ExpectedSelf)
        {
            SmokeRound = 1;
        }
    }
    if (!Match->IsFightActive())
    {
        return;
    }

    const double Now = Match->GetServerWorldTimeSeconds();
    const bool bIdle = Self->GetAction().Action == EBackyardAction::Idle;
    const FVector Delta = Opponent->GetActorLocation() - Self->GetActorLocation();
    const auto Approach = [&]()
    {
        if (Delta.SizeSquared2D() <= FMath::Square(115.0f))
        {
            return true;
        }
        Self->AddMovementInput(Delta.GetSafeNormal2D());
        return false;
    };

    if (Self->GetSlot() == 0)
    {
        if (SmokeStep == 0)
        {
            Self->LightStrike();
            SmokeStepAt = Now;
            ++SmokeStep;
        }
        else if (SmokeStep == 1 && Now > SmokeStepAt + 0.65 && bIdle && Approach())
        {
            Self->LightStrike();
            ++SmokeStep;
        }
        else if (SmokeStep == 2 && bIdle && Opponent->IsGuarding())
        {
            Self->HeavyStrike();
            ++SmokeStep;
        }
        else if (SmokeStep == 3 && Self->GetHealth() == 88 && bIdle && Approach())
        {
            Self->HeavyStrike();
        }
    }
    else if (SmokeStep == 0 && Self->GetHealth() == 88 && bIdle)
    {
        Self->GuardDown();
        ++SmokeStep;
    }
    else if (SmokeStep == 1 && Self->GetHealth() == 83 && bIdle)
    {
        Self->GuardUp();
        Self->Dodge();
        SmokeStepAt = Now;
        ++SmokeStep;
    }
    else if (SmokeStep == 2 && Self->GetAction().Action == EBackyardAction::Dodge)
    {
        UE_LOG(LogTemp, Display, TEXT("Backyard Dodge replicated to client"));
        ++SmokeStep;
    }
    else if (SmokeStep == 3 && Now > SmokeStepAt + 0.75 && bIdle && Approach())
    {
        Self->LightStrike();
        ++SmokeStep;
    }
}

void ABackyardPlayerController::TickGuardSmokeTest(ABackyardFighter& Self, ABackyardFighter& Partner)
{
    const ABackyardGameState* Match = GetWorld()->GetGameState<ABackyardGameState>();
    if (!Match->IsFightActive())
    {
        if (GetPracticePartner()->GetBehavior() != EBackyardPracticeBehavior::Stationary)
        {
            SetPracticeBehavior(EBackyardPracticeBehavior::Stationary);
        }
        return;
    }
    const double Now = Match->GetServerWorldTimeSeconds();
    if (SmokeStep == 0)
    {
        const FVector Delta = Partner.GetActorLocation() - Self.GetActorLocation();
        if (Delta.SizeSquared2D() > FMath::Square(148.0f))
        {
            Self.AddMovementInput(Delta.GetSafeNormal2D());
            return;
        }
        Self.GuardDown();
        SetPracticeBehavior(EBackyardPracticeBehavior::Guarding);
        SmokeStepAt = Now;
        ++SmokeStep;
        return;
    }
    auto* SelfPlayback = Cast<UBackyardFighterAnimInstance>(Self.GetMesh()->GetAnimInstance());
    auto* PartnerPlayback = Cast<UBackyardFighterAnimInstance>(Partner.GetMesh()->GetAnimInstance());
    if (SmokeStep == 1 && Self.IsGuarding() && Partner.IsGuarding() && SelfPlayback && PartnerPlayback &&
        SelfPlayback->GetGuardClip() && PartnerPlayback->GetGuardClip() && Now > SmokeStepAt + .32 &&
        SelfPlayback->GetGuardWeight() > .95f && PartnerPlayback->GetGuardWeight() > .95f)
    {
        if (FParse::Param(FCommandLine::Get(), TEXT("BackyardCaptureSmoke")))
        {
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("GuardHeld.png"), true, false);
        }
        ++SmokeStep;
    }
    else if (SmokeStep == 2 && Now > SmokeStepAt + 1.4)
    {
        FlushPressedKeys();
        SetPracticeBehavior(EBackyardPracticeBehavior::Stationary);
        SmokeStepAt = Now;
        ++SmokeStep;
    }
    else if (SmokeStep == 3 && Now > SmokeStepAt + 0.23 && !Self.IsGuardHeld() && !Partner.IsGuardHeld() &&
        SelfPlayback && PartnerPlayback && SelfPlayback->GetGuardWeight() < .05f &&
        PartnerPlayback->GetGuardWeight() < .05f)
    {
        if (FParse::Param(FCommandLine::Get(), TEXT("BackyardCaptureSmoke")))
        {
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("GuardReleased.png"), true, false);
        }
        UE_LOG(LogTemp, Display, TEXT("BACKYARD_GUARD_SMOKE_OK Guard loop and release on both fighters"));
        ++SmokeStep;
    }
}

void ABackyardPlayerController::TickCounterSmokeTest(ABackyardFighter& Self, ABackyardFighter& Opponent)
{
    const bool bIdle = Self.GetAction().Action == EBackyardAction::Idle;
    if (Self.GetSlot() == 0)
    {
        if (CombatSmokeStep == 0 && bIdle)
        {
            const FVector Delta = Opponent.GetActorLocation() - Self.GetActorLocation();
            if (Delta.SizeSquared2D() > FMath::Square(115.0f))
            {
                Self.AddMovementInput(Delta.GetSafeNormal2D());
                return;
            }
            Self.Kick();
            ++CombatSmokeStep;
        }
        else if (CombatSmokeStep == 1 && bIdle && Self.GetHealth() == 82 && Opponent.GetHealth() == 97)
        {
            Self.Kick();
            ++CombatSmokeStep;
        }
        else if (CombatSmokeStep == 2 && Opponent.GetHealth() == 81 &&
            Self.GetAction().Action == EBackyardAction::Kick)
        {
            // Confirm KickJab on contact. Its follow-up deals seven damage.
            Self.LightStrike();
            ++CombatSmokeStep;
        }
        else if (CombatSmokeStep == 3 && Opponent.GetHealth() == 74)
        {
            UE_LOG(LogTemp, Display, TEXT("BACKYARD_COMBAT_SMOKE_OK Slot=0 Kick Counter"));
            ++CombatSmokeStep;
        }
        return;
    }
    if (CombatSmokeStep == 0 && Opponent.GetAction().Action == EBackyardAction::Kick)
    {
        const double Now = GetWorld()->GetTimeSeconds();
        if (SmokeStepAt == 0)
        {
            SmokeStepAt = Now;
        }
        else if (Now - SmokeStepAt >= 0.10)
        {
            Self.GuardDown();
            ++CombatSmokeStep;
        }
    }
    else if (CombatSmokeStep == 1 && Self.IsCounterReady())
    {
        Self.LightStrike();
        FlushPressedKeys();
        ++CombatSmokeStep;
    }
    else if (CombatSmokeStep == 2 && Self.GetHealth() == 74 && Opponent.GetHealth() == 82)
    {
        UE_LOG(LogTemp, Display, TEXT("BACKYARD_COMBAT_SMOKE_OK Slot=1 Kick Counter"));
        ++CombatSmokeStep;
    }
}

void ABackyardPlayerController::TickComboMatchSmoke()
{
    ABackyardFighter* Self = Cast<ABackyardFighter>(GetPawn());
    if (!Self || Self->GetSlot() == INDEX_NONE)
    {
        return;
    }
    const bool bDriveAttacker = Self->GetSlot() == 1;
    if (!bSmokeSelected && MenuPage == EBackyardMenuPage::Selection)
    {
        ChooseRosterFighter(bDriveAttacker ? 2 : 3);
        ConfirmSelection();
        bSmokeSelected = true;
    }
    ABackyardFighter* Opponent = Self->GetOpponent();
    const ABackyardGameState* Match = GetWorld()->GetGameState<ABackyardGameState>();
    if (!Opponent || !Match || !Match->IsFightActive())
    {
        return;
    }
    if (!bDriveAttacker && bSmokeDefenseGuard != (SmokeStep == 1))
    {
        bSmokeDefenseGuard = SmokeStep == 1;
        if (bSmokeDefenseGuard)
        {
            Self->GuardDown();
        }
        else
        {
            Self->GuardUp();
        }
    }
    TickComboScenario(bDriveAttacker ? *Self : *Opponent, bDriveAttacker ? *Opponent : *Self, bDriveAttacker, false);
}

void ABackyardPlayerController::TickComboScenario(ABackyardFighter& Attacker, ABackyardFighter& Defender,
    bool bDriveAttacker, bool bSolo)
{
    using Break = EBackyardComboBreak;
    using Action = EBackyardAction;
    struct FScenario
    {
        FName Step;
        Break Expected;
        Action SecondInput;
        int32 Hits;
        int32 DefenderHealth;
    };
    static const FScenario Scenarios[] = {
        {NAME_None, Break::Missed, Action::Kick, 0, 100},
        {NAME_None, Break::Blocked, Action::Kick, 0, 100},
        {TEXT("DoubleJab"), Break::None, Action::LightStrike, 2, 80},
        {TEXT("PunchKick"), Break::None, Action::Kick, 2, 54},
        {TEXT("ThreePiece"), Break::None, Action::LightStrike, 3, 14},
        {NAME_None, Break::TooLate, Action::Kick, 1, 2}
    };
    const int32 ScenarioCount = UE_ARRAY_COUNT(Scenarios) - (bSolo ? 0 : 1);
    if (SmokeStep >= ScenarioCount)
    {
        return;
    }
    const FScenario& Scenario = Scenarios[SmokeStep];
    const FBackyardComboFeedback& Feedback = Attacker.GetComboFeedback();
    const int32 InputCount = Scenario.Hits == 3 ? 3 : 2;
    if (Feedback.VisibleUntil > 0 && Feedback.Step == Scenario.Step && Feedback.Break == Scenario.Expected &&
        Feedback.Hits == Scenario.Hits && Defender.GetHealth() == Scenario.DefenderHealth &&
        (!bDriveAttacker || CombatSmokeStep == InputCount))
    {
        if (Scenario.Hits == 3 && bSolo && FParse::Param(FCommandLine::Get(), TEXT("BackyardCaptureSmoke")))
        {
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("ComboPlaytest.png"), true, false);
        }
        UE_LOG(LogTemp, Display, TEXT("BACKYARD_COMBO_CASE Slot=%d Case=%d Health=%d"),
            bDriveAttacker ? Attacker.GetSlot() : Defender.GetSlot(), SmokeStep, Defender.GetHealth());
        CombatSmokeStep = 0;
        if (++SmokeStep == ScenarioCount)
        {
            UE_LOG(LogTemp, Display, TEXT("BACKYARD_COMBO_SMOKE_OK Slot=%d"),
                bDriveAttacker ? Attacker.GetSlot() : Defender.GetSlot());
        }
        return;
    }
    if (!bDriveAttacker)
    {
        return;
    }

    const FBackyardActionState& State = Attacker.GetAction();
    if (CombatSmokeStep == 0)
    {
        if (State.Action != Action::Idle || Defender.GetAction().Action != Action::Idle ||
            Defender.IsGuarding() != (SmokeStep == 1))
        {
            return;
        }
        const FVector Delta = Defender.GetActorLocation() - Attacker.GetActorLocation();
        if (SmokeStep != 0 && Delta.SizeSquared2D() > FMath::Square(112.0f))
        {
            Attacker.AddMovementInput(Delta.GetSafeNormal2D());
            return;
        }
        Attacker.LightStrike();
        ++CombatSmokeStep;
    }
    else if (CombatSmokeStep == 1 && State.Action == Action::LightStrike && State.ComboStep.IsNone())
    {
        const ABackyardGameState* Match = GetWorld()->GetGameState<ABackyardGameState>();
        if (Scenario.Expected == Break::TooLate && Match->GetServerWorldTimeSeconds() - State.StartedAt < 0.41)
        {
            return;
        }
        if (Scenario.SecondInput == Action::Kick)
        {
            Attacker.Kick();
        }
        else
        {
            Attacker.LightStrike();
        }
        ++CombatSmokeStep;
    }
    else if (CombatSmokeStep == 2 && InputCount == 3 && State.ComboStep == FName(TEXT("DoubleJab")))
    {
        Attacker.HeavyStrike();
        ++CombatSmokeStep;
    }
}
#endif
