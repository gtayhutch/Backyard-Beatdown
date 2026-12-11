#pragma once

#include "BackyardFighter.h"
#include "Engine/DeveloperSettings.h"
#include "BackyardComboSettings.generated.h"

USTRUCT()
struct FBackyardComboLink
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category="Route")
    FName Step;

    UPROPERTY(EditAnywhere, Category="Route")
    int32 FighterIndex = INDEX_NONE;

    UPROPERTY(EditAnywhere, Category="Route")
    bool bSignature = false;

    bool Supports(int32 Index) const { return FighterIndex == INDEX_NONE || FighterIndex == Index; }

    UPROPERTY(EditAnywhere, Category="Route")
    FName After = "LightStrike";

    UPROPERTY(EditAnywhere, Category="Route")
    EBackyardAction Input = EBackyardAction::LightStrike;

    UPROPERTY(EditAnywhere, Category="Route")
    FString Label;

    UPROPERTY(EditAnywhere, Category="Timing", meta=(ClampMin="0.0"))
    float DelayAfterHit = 0.07f;

    UPROPERTY(EditAnywhere, Category="Timing", meta=(ClampMin="0.0"))
    float LatestInputAfterHit = 0.19f;

    UPROPERTY(EditAnywhere, Category="Timing", meta=(ClampMin="0.01"))
    float Startup = 0.10f;

    UPROPERTY(EditAnywhere, Category="Timing", meta=(ClampMin="0.02"))
    float Duration = 0.37f;

    UPROPERTY(EditAnywhere, Category="Contact", meta=(ClampMin="1.0"))
    float Range = 155.0f;

    UPROPERTY(EditAnywhere, Category="Contact", meta=(ClampMin="1"))
    int32 Damage = 8;

    UPROPERTY(EditAnywhere, Category="Contact", meta=(ClampMin="0"))
    int32 Chip = 0;
};

UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="Backyard Combos"))
class UBackyardComboSettings : public UDeveloperSettings
{
    GENERATED_BODY()

public:
    UPROPERTY(Config, EditAnywhere, Category="Fighter")
    TArray<FBackyardComboLink> Links;

    const FBackyardComboLink* FindLink(FName After, EBackyardAction Input, int32 Index) const;
    const FBackyardComboLink* FindStep(FName Step) const;
    double GetRequiredHitStun(FName After, int32 Index) const;
    FString DescribeInputs(const FBackyardComboLink& Link) const;
};
