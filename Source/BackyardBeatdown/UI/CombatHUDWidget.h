#pragma once

#include "Blueprint/UserWidget.h"
#include "CombatHUDWidget.generated.h"

class UProgressBar;
class UTextBlock;
struct FMatchStateSnapshot;

USTRUCT(BlueprintType)
struct FHUDFighterViewModel
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly) float HealthPercent = 1;
    UPROPERTY(BlueprintReadOnly) float RecoverableHealthPercent = 0;
    UPROPERTY(BlueprintReadOnly) float HeatPercent = 0;
    UPROPERTY(BlueprintReadOnly) bool bInRage = false;
    UPROPERTY(BlueprintReadOnly) bool bInHeat = false;
    UPROPERTY(BlueprintReadOnly) int32 RoundWins = 0;
    UPROPERTY(BlueprintReadOnly) int32 ComboHitCount = 0;
    UPROPERTY(BlueprintReadOnly) int32 ComboDamage = 0;
};

USTRUCT(BlueprintType)
struct FHUDViewModel
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly) FHUDFighterViewModel FighterOne;
    UPROPERTY(BlueprintReadOnly) FHUDFighterViewModel FighterTwo;
    UPROPERTY(BlueprintReadOnly) int32 TimerSeconds = 60;
    UPROPERTY(BlueprintReadOnly) int32 RoundNumber = 1;
    UPROPERTY(BlueprintReadOnly) uint8 Phase = 0;
    UPROPERTY(BlueprintReadOnly) FText ActiveBannerText;
    UPROPERTY(BlueprintReadOnly) FText RoundStatusText;

    static FHUDViewModel FromSnapshot(const FMatchStateSnapshot& Snapshot);
};

UCLASS(Blueprintable)
class BACKYARDBEATDOWN_API UCombatHUDWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    void UpdateFromViewModel(const FHUDViewModel& ViewModel);
    UFUNCTION(BlueprintCallable, Category="Combat HUD")
    void ShowCalloutBanner(int32 Side, FText CalloutText);

protected:
    virtual void NativeOnInitialized() override;
    virtual void NativeTick(const FGeometry& Geometry, float DeltaSeconds) override;

    UFUNCTION(BlueprintImplementableEvent, Category="Combat HUD")
    void OnViewModelUpdated(const FHUDViewModel& ViewModel);

    UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UProgressBar> P1Health;
    UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UProgressBar> P2Health;
    UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UProgressBar> P1Recoverable;
    UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UProgressBar> P2Recoverable;
    UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UProgressBar> P1Heat;
    UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UProgressBar> P2Heat;
    UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UTextBlock> P1Status;
    UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UTextBlock> P2Status;
    UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UTextBlock> P1Callout;
    UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UTextBlock> P2Callout;
    UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UTextBlock> Timer;
    UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UTextBlock> RoundStatus;
    UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UTextBlock> Banner;

private:
    float CalloutSeconds[2]{};
};
