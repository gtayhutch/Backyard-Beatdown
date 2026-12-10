#pragma once

#include "Components/ActorComponent.h"
#include "CombatPresentationBus.h"
#include "FighterFeedbackComponent.generated.h"

class AFightingCameraActor;
class AFightingCharacterPawn;
class USoundBase;
struct FMatchStateSnapshot;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FFightingHitEvent, FHitPresentationEvent, Event);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FFightingHomingEvent, int32, FighterIndex, FVector, Origin);

UCLASS(ClassGroup=(Fighting), meta=(BlueprintSpawnableComponent))
class BACKYARDBEATDOWN_API UFighterFeedbackComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UPROPERTY(BlueprintAssignable, Category="Combat")
    FFightingHitEvent OnHitConfirmed;

    UPROPERTY(BlueprintAssignable, Category="Combat")
    FFightingHitEvent OnCounterHit;

    UPROPERTY(BlueprintAssignable, Category="Combat")
    FFightingHitEvent OnAttackBlocked;

    UPROPERTY(BlueprintAssignable, Category="Combat")
    FFightingHitEvent OnPowerCrushAbsorb;

    UPROPERTY(BlueprintAssignable, Category="Combat")
    FFightingHomingEvent OnHomingMoveStarted;

    UPROPERTY(BlueprintAssignable, Category="Combat")
    FFightingHitEvent OnTornado;

    UPROPERTY(BlueprintAssignable, Category="Combat")
    FFightingHitEvent OnWallSplat;

    UPROPERTY(BlueprintAssignable, Category="Combat")
    FFightingHitEvent OnWallBreak;

    UPROPERTY(BlueprintAssignable, Category="Combat")
    FFightingHitEvent OnThrowEvent;

    UPROPERTY(BlueprintAssignable, Category="Combat")
    FFightingHitEvent OnWhiffSwing;

    UPROPERTY(BlueprintAssignable, Category="Combat")
    FFightingHitEvent OnRoundKO;

    UPROPERTY(EditAnywhere, Category="Combat")
    TMap<EHitPresentationType, TObjectPtr<USoundBase>> Sounds;

    UPROPERTY(EditAnywhere, Category="Verification")
    bool bDrawDebugFeedback = false;

    UFUNCTION(BlueprintCallable, Category="Combat")
    void TriggerKOSlowMo(float DurationSeconds, float TimeDilation);

    void Dispatch(const FHitPresentationEvent& Event);
    void TickPresentation(const FMatchStateSnapshot& State);
    float ConsumeSimulationRate(float DeltaSeconds);
    void ResetPresentation();

    DECLARE_MULTICAST_DELEGATE_OneParam(FFeedbackObserver, const FHitPresentationEvent&);
    FFeedbackObserver OnPresented;

private:
    AFightingCameraActor* FindCamera();
    TWeakObjectPtr<AFightingCameraActor> Camera;
    TWeakObjectPtr<AFightingCharacterPawn> Fighters[2];
    bool bShakeFighter[2]{};
    bool bShakeDirection = false;
    float SlowMoSeconds = 0.0f;
    float SlowMoRate = 1.0f;
};
