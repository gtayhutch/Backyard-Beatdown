#pragma once

#include "GameFramework/Actor.h"
#include "../SimCore/Types/SimTypes.h"
#include "CombatPresentationBus.h"
#include "RollbackPlaytest.h"
#include "FightingMatchManager.generated.h"

class UStageDataAsset;
class UFighterInputBridge;
class UFighterFeedbackComponent;
class UFighterMovesetDataAsset;
class UCombatHUDWidget;
class UTrainingModeManager;
class UTrainingOverlayWidget;
class USimDebugRenderer;

inline constexpr double kFixedDeltaSeconds = 1.0 / kSimTickRate;

UCLASS()
class BACKYARDBEATDOWN_API AFightingMatchManager : public AActor
{
    GENERATED_BODY()

public:
    AFightingMatchManager();
    void Tick(float DeltaTime) override;

    void StepSimulation(const FFrameInputPair& Inputs, bool bIsResimulating);
    void StepLocalFrame(const FFrameInputPair& Inputs);
    void SaveState(FMatchStateSnapshot& OutSnapshot) const;
    void LoadState(const FMatchStateSnapshot& InSnapshot);
    void LoadRollbackState(const FMatchStateSnapshot& InSnapshot);
    void RestartMatch();
    void SetRoundTimer(int32 Frames)
    {
        if (!IsRollbackActive() && !bIsRollbackPeer) { Simulation.SetRoundTimer(Frames); }
    }
    const FMovementConfig& GetMovementConfig() const { return Simulation.GetMovementConfig(); }
    UTrainingModeManager* GetTrainingMode() const { return TrainingMode; }
    void SetTrainingMode(bool bEnabled);
    void SetDebugBoxes(bool bEnabled) { bDrawSpatialDebug = bEnabled; }
    void SetNetworkStats(bool bEnabled) { bShowNetworkStats = bEnabled; }
    bool IsRollbackPeer() const { return bIsRollbackPeer; }
    bool IsRollbackActive() const { return RollbackPlaytest.IsValid(); }
    bool StartRollbackPlaytest();
    const FMatchStateSnapshot& GetCurrentSnapshot() const { return Simulation.GetCurrentSnapshot(); }
    const FMatchStateSnapshot& GetPreviousSnapshot() const { return PreviousSnapshot; }
    float GetRenderAlpha() const { return RenderAlpha; }
    void SetDebugMovementInput(const FFrameInputPair& Inputs)
    {
        CurrentInputs = Inputs;
        bDebugInputOverride = true;
    }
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

    UPROPERTY(EditAnywhere, Category="Simulation|Match")
    bool bEnableMatchFlow = false;

    UPROPERTY(EditAnywhere, Category="Simulation|Match")
    TSubclassOf<UCombatHUDWidget> CombatHUDClass;

    UPROPERTY(EditAnywhere, Category="Simulation|Training")
    bool bIsTrainingMode = false;

    UPROPERTY(EditAnywhere, Category="Simulation|Training")
    TSubclassOf<UTrainingOverlayWidget> TrainingOverlayClass;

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
    void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    friend class FRollbackPlaytest;
    void ReadPlayerInput();
    void ReadDebugKeyboard();
    void HandlePresentedEvent(const FHitPresentationEvent& Event);
    void DrawInputDebug();
    void UpdateWidgets();

    UPROPERTY(VisibleAnywhere, Category="Simulation|Input")
    TObjectPtr<UFighterInputBridge> InputBridge;

    UPROPERTY(VisibleAnywhere, Category="Simulation|Feedback")
    TObjectPtr<UFighterFeedbackComponent> Feedback;

    UPROPERTY(Transient)
    TObjectPtr<UCombatHUDWidget> CombatHUD;

    UPROPERTY(VisibleAnywhere, Category="Simulation|Training")
    TObjectPtr<UTrainingModeManager> TrainingMode;

    UPROPERTY(VisibleAnywhere, Category="Simulation|Training")
    TObjectPtr<USimDebugRenderer> DebugRenderer;

    UPROPERTY(Transient)
    TObjectPtr<UTrainingOverlayWidget> TrainingOverlay;

    FCombatPresentationBus PresentationBus;
    TUniquePtr<FRollbackPlaytest> RollbackPlaytest;
    TWeakObjectPtr<AFightingMatchManager> RollbackPeer;
    bool bIsRollbackPeer = false;
    bool bShowNetworkStats = false;

    FMatchStateSnapshot DebugSavedState{};
    uint8 PreviousStageDebugKeys = 0;
    bool bHasDebugSavedState = false;
    int32 LastInputDebugFrame = -1;
    FDelegateHandle PresentedHandle;
    bool bDebugInputOverride = false;
    bool bLastHUDRage[2] = {false, false};
    uint32 LastHUDResetSerial = 0;

    FFightingSimulation Simulation;
    FMatchStateSnapshot PreviousSnapshot{};
    FFrameInputPair CurrentInputs{};
    double Accumulator = 0;
    float RenderAlpha = 0;
    bool bTestMotion = false;
    bool bSimulationPaused = false;
    uint32 VisualResetSerial = 0;
};
