#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Input/Reply.h"
#include "Styling/SlateBrush.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "BackyardPlayer.generated.h"

class ABackyardFighter;
class ABackyardPracticeOpponent;
class ABackyardSelectionStage;
class SEditableTextBox;
class STextBlock;
class SWidget;
class UTexture2D;
enum class EBackyardPracticeBehavior : uint8;

enum class EBackyardMenuPage : uint8
{
    Closed,
    Studio,
    Warning,
    Title,
    Join,
    Selection,
    Pause
};

enum class EBackyardSelectionFlow : uint8 { Solo, Host, Online };

UCLASS()
class UBackyardStartupState : public UGameInstanceSubsystem
{
    GENERATED_BODY()

public:
    bool bWarningAcknowledged = false;
};

UCLASS()
class ABackyardCamera : public APlayerCameraManager
{
    GENERATED_BODY()

public:
    void UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime) override;
    void TriggerImpactShake(bool bBlocked, bool bHeavy);

private:
    FVector Focus = FVector::ZeroVector;
    float Pullback = 550;
    bool bCameraInitialized = false;
    float ShakeTimeRemaining = 0.0f;
    float ShakeDuration = 0.0f;
    float ShakeIntensity = 0.0f;
};

UCLASS()
class ABackyardHUD : public AHUD
{
    GENERATED_BODY()

public:
    void DrawHUD() override;
};

UCLASS()
class ABackyardPlayerController : public APlayerController
{
    GENERATED_BODY()

public:
    ABackyardPlayerController();
    void BeginPlay() override;
    void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    void SetupInputComponent() override;
    void FlushPressedKeys() override;
    bool IsMenuVisible() const { return Menu.IsValid(); }
    bool IsTitleScreenVisible() const;
    ABackyardSelectionStage* GetSelectionStage() const { return SelectionStage; }

private:
    void ToggleMenu();
    void HideMenu();
    void InitializeStudioLogo();
    void PresentMenu(EBackyardMenuPage Page, TSharedRef<SWidget> Content,
        TSharedPtr<SWidget> InitialFocus = nullptr);
    void ShowStudioSplash();
    void AdvanceStudioSplash();
    void ShowContentWarning();
    void ShowTitleMenu(bool bJoin = false);
    void ShowSelection(EBackyardSelectionFlow Flow);
    FReply SetSelectionSlot(bool bPartner);
    FReply ChooseRosterFighter(int32 Index);
    FReply ChooseArena(int32 Index);
    FReply ConfirmSelection();
    FReply BackFromSelection();
    UFUNCTION(Server, Reliable)
    void ServerConfirmFighter(int32 Index);
    UFUNCTION(Client, Reliable)
    void ClientFighterConfirmed();
    void ShowPauseMenu();
    FReply AcknowledgeWarning();
    FReply OpenJoinMenu();
    FReply BackToTitle();
    FReply QuitGame();
    ABackyardPracticeOpponent* GetPracticePartner() const;
    FReply SetPracticeBehavior(EBackyardPracticeBehavior Behavior);
    FReply StartSoloPractice();
    FReply HostMatch();
    FReply JoinMatch();
    FReply LeaveMatch();
    FReply CloseMenu();

    TSharedPtr<SWidget> Menu;
    TSharedPtr<SEditableTextBox> Address;
    TSharedPtr<STextBlock> PracticeError;
    bool bPausedForPracticeMenu = false;
    EBackyardMenuPage MenuPage = EBackyardMenuPage::Closed;
    EBackyardSelectionFlow SelectionFlow = EBackyardSelectionFlow::Solo;
    int32 SelectedFighter = 0;
    int32 SelectedPartner = 1;
    int32 SelectedArena = 0;
    bool bSelectingPartner = false;
    FTimerHandle StudioSplashTimer;
    FSlateBrush StudioLogoBrush;

    UPROPERTY()
    TObjectPtr<UTexture2D> StudioLogo;

    UPROPERTY()
    TObjectPtr<ABackyardSelectionStage> SelectionStage;

#if !UE_BUILD_SHIPPING
public:
    void PlayerTick(float DeltaTime) override;

private:
    void TickSmokeTest();
    void TickPracticeSmokeTest();
    void TickGuardSmokeTest(ABackyardFighter& Self, ABackyardFighter& Partner);
    void TickCounterSmokeTest(ABackyardFighter& Self, ABackyardFighter& Opponent);
    void TickComboMatchSmoke();
    void TickComboScenario(ABackyardFighter& Attacker, ABackyardFighter& Defender, bool bDriveAttacker, bool bSolo);
    bool bSmokeTest = false;
    bool bPracticeSmokeTest = false;
    bool bComboSmokeTest = false;
    bool bGuardSmokeTest = false;
    bool bSmokeDefenseGuard = false;
    bool bPracticeSmokeSawLogo = false;
    bool bPracticeSmokeSawWarning = false;
    bool bSmokeSelected = false;
    int32 SmokeStep = 0;
    int32 SmokeRound = 0;
    int32 CombatSmokeStep = 0;
    double SmokeStepAt = 0;
    FVector PracticeStartPosition = FVector::ZeroVector;
#endif
};
