#pragma once

#include "Blueprint/UserWidget.h"
#include "../SimCore/Types/SimTypes.h"
#include "TrainingOverlayWidget.generated.h"

USTRUCT(BlueprintType)
struct FTrainingFrameDataReadout
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly) int32 StartupFrames = 0;
    UPROPERTY(BlueprintReadOnly) int32 ActiveFrames = 0;
    UPROPERTY(BlueprintReadOnly) int32 RecoveryFrames = 0;
    UPROPERTY(BlueprintReadOnly) int32 CurrentStateFrame = 0;
    UPROPERTY(BlueprintReadOnly) int32 TotalFrames = 0;
    UPROPERTY(BlueprintReadOnly) int32 FrameAdvantage = 0;
    UPROPERTY(BlueprintReadOnly) bool bHasAdvantage = false;
    UPROPERTY(BlueprintReadOnly) EFighterState State = EFighterState::Idle;
};

UCLASS(Blueprintable)
class BACKYARDBEATDOWN_API UTrainingOverlayWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    void CaptureFrame(const FMatchStateSnapshot& State, const FResolvedFrameHits& Hits,
        const FBakedMoveset& First, const FBakedMoveset& Second);
    void ResetHistory();
    void SetTrainingStatus(FString Status) { TrainingStatus = MoveTemp(Status); }
    const FTrainingFrameDataReadout& GetReadout(int32 Side) const { return FighterData[Side]; }

protected:
    virtual void NativeOnInitialized() override;
    UFUNCTION(BlueprintImplementableEvent, Category="Training")
    void OnFrameDataUpdated(const FTrainingFrameDataReadout& FighterOne, const FTrainingFrameDataReadout& FighterTwo);

    virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling,
        FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bParentEnabled) const override;

private:
    struct FInputEntry
    {
        FSimInputFrame Input{};
        int32 Frames = 0;
    };
    static constexpr int32 TimelineLength = 40;
    static constexpr int32 InputHistoryLength = 16;
    FTrainingFrameDataReadout FighterData[2]{};
    EFighterState Timeline[2][TimelineLength]{};
    FInputEntry Inputs[InputHistoryLength]{};
    FString TrainingStatus;
    int32 TimelineHead = 0;
    int32 InputHead = 0;
    int32 InputCount = 0;
};
