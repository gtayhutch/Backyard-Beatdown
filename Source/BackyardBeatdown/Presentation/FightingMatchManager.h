#pragma once

#include "GameFramework/Actor.h"
#include "../SimCore/Types/SimTypes.h"
#include "CombatPresentationBus.h"
#include "FightingMatchManager.generated.h"

class UStageDataAsset;
class UFighterInputBridge;
class UFighterFeedbackComponent;
class UFighterMovesetDataAsset;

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
    UFighterInputBridge* GetInputBridge() const { return InputBridge; }
    UFighterFeedbackComponent* GetFeedback() const { return Feedback; }
    void FlushCombatFeedback();
    const UFighterMovesetDataAsset* GetMovesetAsset(int32 FighterIndex) const;
    uint32 GetVisualResetSerial() const { return VisualResetSerial; }
    bool IsSimulationPaused() const { return bSimulationPaused; }
    void SetSimulationPaused(bool bPause);
    void StepPausedFrame();
    const FFrameHits& GetFrameHits() const { return Simulation.GetFrameHits(); }
    const FResolvedFrameHits& GetResolvedHits() const { return Simulation.GetResolvedHits(); }
    const FBakedMoveset& GetBakedMoveset(int32 FighterIndex) const { return Simulation.GetMoveset(FighterIndex); }

    UPROPERTY(EditAnywhere, Category="Simulation|Stage")
    TObjectPtr<UStageDataAsset> StageDataAsset;

    UPROPERTY(EditAnywhere, Category="Simulation|Moveset")
    TObjectPtr<UFighterMovesetDataAsset> FighterOneMoveset;

    UPROPERTY(EditAnywhere, Category="Simulation|Moveset")
    TObjectPtr<UFighterMovesetDataAsset> FighterTwoMoveset;

    UPROPERTY(EditAnywhere, Category="Simulation|Verification")
    bool bRunStartupSelfTest = false;

    UPROPERTY(EditAnywhere, Category="Simulation|Verification")
    bool bDrawSpatialDebug = false;

    UPROPERTY(EditAnywhere, Category="Simulation|Verification")
    bool bEnableDebugKeyboard = false;

    UPROPERTY(EditAnywhere, Category="Simulation|Verification")
    bool bEnableFighterInput = true;

    UFUNCTION(BlueprintCallable, Category="Simulation|Verification")
    bool RunSystem01DeterminismTest();

protected:
    void BeginPlay() override;

private:
    void ReadDebugKeyboard();
    void DrawSpatialDebug() const;
    void DrawStageDebug() const;
    void DrawInputDebug();
    void DrawCombatDebug() const;

    UPROPERTY(VisibleAnywhere, Category="Simulation|Input")
    TObjectPtr<UFighterInputBridge> InputBridge;

    UPROPERTY(VisibleAnywhere, Category="Simulation|Feedback")
    TObjectPtr<UFighterFeedbackComponent> Feedback;

    FCombatPresentationBus PresentationBus;

    FMatchStateSnapshot DebugSavedState{};
    uint8 PreviousStageDebugKeys = 0;
    bool bHasDebugSavedState = false;
    int32 LastInputDebugFrame = -1;

    FFightingSimulation Simulation;
    FMatchStateSnapshot PreviousSnapshot{};
    FFrameInputPair CurrentInputs{};
    double Accumulator = 0;
    float RenderAlpha = 0;
    bool bTestMotion = false;
    bool bSimulationPaused = false;
    uint32 VisualResetSerial = 0;
};
