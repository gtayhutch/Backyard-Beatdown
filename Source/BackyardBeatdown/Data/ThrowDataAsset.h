#pragma once

#include "Engine/DataAsset.h"
#include "../SimCore/Combat/ThrowTypes.h"
#include "ThrowDataAsset.generated.h"

class UAnimSequence;

UCLASS(BlueprintType)
class BACKYARDBEATDOWN_API UThrowDataAsset : public UPrimaryDataAsset
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere, Category="Animation")
    TObjectPtr<UAnimSequence> AnimSequence;

    UPROPERTY(EditAnywhere, Category="Throw")
    uint8 RequiredDirection = 0;

    UPROPERTY(EditAnywhere, Category="Throw")
    uint8 RequiredButtonMask = 5;

    UPROPERTY(EditAnywhere, Category="Throw")
    EMotionType RequiredMotion = EMotionType::None;

    UPROPERTY(EditAnywhere, Category="Throw")
    EThrowCategory Category = EThrowCategory::Generic;

    UPROPERTY(EditAnywhere, Category="Throw")
    EThrowBreakButton BreakButton = EThrowBreakButton::AnyGeneric_1Or2;

    UPROPERTY(EditAnywhere, Category="Throw")
    uint8 EndKnockdownOrientation = 0;

    UPROPERTY(EditAnywhere, Category="Throw")
    int32 StartupFrames = 12;

    UPROPERTY(EditAnywhere, Category="Throw")
    int32 ActiveFrames = 2;

    UPROPERTY(EditAnywhere, Category="Throw")
    int32 WhiffRecoveryFrames = 26;

    UPROPERTY(EditAnywhere, Category="Throw")
    float ThrowRange = 115.0f;

    UPROPERTY(EditAnywhere, Category="Throw")
    float MaxAngleToleranceDeg = 45.0f;

    UPROPERTY(EditAnywhere, Category="Throw")
    int32 BreakWindowFrames = 20;

    UPROPERTY(EditAnywhere, Category="Throw")
    int32 TotalLockFrames = 65;

    UPROPERTY(EditAnywhere, Category="Throw")
    int32 Damage = 35;

    UPROPERTY(EditAnywhere, Category="Throw")
    int32 BreakAttackerAdvantage = 0;

    UPROPERTY(EditAnywhere, Category="Throw")
    bool bTriggersWallSplat = false;

    UPROPERTY(EditAnywhere, Category="Throw")
    bool bSideSwitchOnComplete = false;

    bool Bake(int32 ThrowID, FBakedThrow& OutThrow) const;
};
