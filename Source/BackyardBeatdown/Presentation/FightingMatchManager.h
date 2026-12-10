#pragma once

#include "GameFramework/Actor.h"
#include "../SimCore/Types/SimTypes.h"
#include "FightingMatchManager.generated.h"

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

    UPROPERTY(EditAnywhere, Category="Simulation|Verification")
    bool bRunStartupSelfTest = false;

    UFUNCTION(BlueprintCallable, Category="Simulation|Verification")
    bool RunSystem01DeterminismTest();

protected:
    void BeginPlay() override;

private:
    FFightingSimulation Simulation;
    FMatchStateSnapshot PreviousSnapshot{};
    FFrameInputPair CurrentInputs{};
    double Accumulator = 0;
    float RenderAlpha = 0;
    bool bTestMotion = false;
};
