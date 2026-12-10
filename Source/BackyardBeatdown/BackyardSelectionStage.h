#pragma once

#include "Camera/CameraTypes.h"
#include "GameFramework/Actor.h"
#include "Styling/SlateBrush.h"
#include "BackyardSelectionStage.generated.h"

class USceneCaptureComponent2D;
class USkeletalMeshComponent;

UCLASS()
class ABackyardSelectionStage : public AActor
{
    GENERATED_BODY()

public:
    ABackyardSelectionStage();
    void BuildStage(bool bShowPartner);
    void SetFighters(int32 Fighter, int32 Partner);
    void GetView(FMinimalViewInfo& View) const;
    const FSlateBrush* GetPortrait(int32 Fighter) const;
    void Tick(float DeltaSeconds) override;

private:
    UPROPERTY()
    TObjectPtr<USkeletalMeshComponent> PlayerPreview;

    UPROPERTY()
    TObjectPtr<USkeletalMeshComponent> PartnerPreview;

    UPROPERTY()
    TArray<TObjectPtr<USceneCaptureComponent2D>> PortraitCameras;

    TArray<FSlateBrush> Portraits;
    float PortraitWarmup = 0;
    int32 PortraitPasses = 0;
    bool bTwoFighters = false;
};
