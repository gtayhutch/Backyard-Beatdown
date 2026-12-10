#pragma once

#include "GameFramework/Actor.h"
#include "../SimCore/Types/SimTypes.h"
#include "FightingMatchManager.generated.h"

class UStageDataAsset;

inline constexpr double kFixedDeltaSeconds = 1.0 / kSimTickRate;

UCLASS()
class BACKYARDBEATDOWN_API AFightingMatchManager : public AActor
{
    GENERATED_BODY()

public:
    AFightingMatchManager();
    void Tick(float DeltaTime) override;

    void StepSimulation(const FFrameInputPair& Inputs, bool bIsResimulating);
    void SaveState(FMatchStateSnapshot& OutSnapshot) const;
    void LoadState(const FMatchStateSnapshot& InSnapshot);
    const FMatchStateSnapshot& GetCurrentSnapshot() const { return Simulation.GetCurrentSnapshot(); }
    const FMatchStateSnapshot& GetPreviousSnapshot() const { return PreviousSnapshot; }
    float GetRenderAlpha() const { return RenderAlpha; }
    void SetDebugMovementInput(const FFrameInputPair& Inputs) { CurrentInputs = Inputs; }
    const FBakedStage& GetBakedStage() const { return Simulation.GetStage(); }

    UPROPERTY(EditAnywhere, Category="Simulation|Stage")
    TObjectPtr<UStageDataAsset> StageDataAsset;

    UPROPERTY(EditAnywhere, Category="Simulation|Verification")
    bool bRunStartupSelfTest = false;

    UPROPERTY(EditAnywhere, Category="Simulation|Verification")
    bool bDrawSpatialDebug = false;

    UPROPERTY(EditAnywhere, Category="Simulation|Verification")
    bool bEnableDebugKeyboard = false;

    UFUNCTION(BlueprintCallable, Category="Simulation|Verification")
    bool RunSystem01DeterminismTest();

protected:
    void BeginPlay() override;

private:
    void ReadDebugKeyboard();
    void DrawSpatialDebug() const;
    void DrawStageDebug() const;

    FMatchStateSnapshot DebugSavedState{};
    uint8 PreviousStageDebugKeys = 0;
    bool bHasDebugSavedState = false;

    FFightingSimulation Simulation;
    FMatchStateSnapshot PreviousSnapshot{};
    FFrameInputPair CurrentInputs{};
    double Accumulator = 0;
    float RenderAlpha = 0;
    bool bTestMotion = false;
};
