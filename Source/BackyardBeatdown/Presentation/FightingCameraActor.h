#pragma once

#include "Camera/CameraActor.h"
#include "FightingCameraActor.generated.h"

class AFightingMatchManager;

UCLASS(Blueprintable)
class BACKYARDBEATDOWN_API AFightingCameraActor : public ACameraActor
{
    GENERATED_BODY()

public:
    AFightingCameraActor();
    void Tick(float DeltaSeconds) override;
    void AddCameraOffset(const FVector& LocalOffset, const FRotator& RotationOffset, float FOVOffset);
    void ClearCameraOffsets();

    FVector GetOrbitNormal() const { return OrbitNormal; }
    FVector GetFocusPoint() const { return FocusPoint; }

    UPROPERTY(EditInstanceOnly, Category="Fighting Camera")
    TWeakObjectPtr<AFightingMatchManager> MatchManager;

    UPROPERTY(EditAnywhere, Category="Fighting Camera|Framing", meta=(ClampMin="1"))
    float MinDistance = 260.0f;

    UPROPERTY(EditAnywhere, Category="Fighting Camera|Framing", meta=(ClampMin="1"))
    float MaxDistance = 580.0f;

    UPROPERTY(EditAnywhere, Category="Fighting Camera|Framing")
    float BaseDistance = 285.0f;

    UPROPERTY(EditAnywhere, Category="Fighting Camera|Framing")
    float BaseFocusHeight = 105.0f;

    UPROPERTY(EditAnywhere, Category="Fighting Camera|Framing")
    float DistanceScale = 0.60f;

    UPROPERTY(EditAnywhere, Category="Fighting Camera|Framing")
    float HeightZoomScale = 1.15f;

    UPROPERTY(EditAnywhere, Category="Fighting Camera|Framing")
    float BaseCameraHeight = 85.0f;

    UPROPERTY(EditAnywhere, Category="Fighting Camera|Smoothing", meta=(ClampMin="0.1"))
    float OrbitInterpSpeed = 6.0f;

    UPROPERTY(EditAnywhere, Category="Fighting Camera|Smoothing", meta=(ClampMin="0.1"))
    float FramingInterpSpeed = 8.0f;

    UPROPERTY(EditAnywhere, Category="Fighting Camera|Stage", meta=(ClampMin="0"))
    float WallMargin = 45.0f;

protected:
    void BeginPlay() override;

private:
    FVector OrbitNormal = FVector(0.0, 1.0, 0.0);
    FVector FocusPoint = FVector::ZeroVector;
    double BoomDistance = 0.0;
    float BaseFOV = 48.0f;
    bool bHasFrame = false;
    uint32 LastVisualResetSerial = 0;
    FVector PendingLocationOffset = FVector::ZeroVector;
    FRotator PendingRotationOffset = FRotator::ZeroRotator;
    float PendingFOVOffset = 0.0f;
};
