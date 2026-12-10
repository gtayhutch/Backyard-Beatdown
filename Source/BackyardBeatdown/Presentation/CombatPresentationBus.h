#pragma once

#include "CoreMinimal.h"
#include "../SimCore/Combat/MoveTypes.h"
#include "CombatPresentationBus.generated.h"

class AFightingMatchManager;
class UFighterFeedbackComponent;
struct FMatchStateSnapshot;

UENUM(BlueprintType)
enum class EHitPresentationType : uint8
{
    NormalHit, CounterHit, Blocked, PowerCrushAbsorb, HomingTrail, Tornado, WallSplat, WallBreak,
    ThrowConnect, ThrowBreak, WhiffSwing, RoundKO
};

USTRUCT(BlueprintType)
struct FHitPresentationEvent
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category="Combat")
    int32 SimFrame = 0;

    UPROPERTY(BlueprintReadOnly, Category="Combat")
    int32 AttackerIndex = 0;

    UPROPERTY(BlueprintReadOnly, Category="Combat")
    int32 DefenderIndex = 1;

    UPROPERTY(BlueprintReadOnly, Category="Combat")
    EHitPresentationType Type = EHitPresentationType::NormalHit;

    UPROPERTY(BlueprintReadOnly, Category="Combat")
    FVector WorldLocation = FVector::ZeroVector;

    UPROPERTY(BlueprintReadOnly, Category="Combat")
    int32 Damage = 0;

    UPROPERTY(BlueprintReadOnly, Category="Combat")
    EHitLevel HitLevel = EHitLevel::Mid;
};

class FCombatPresentationBus
{
public:
    void RecordFrame(const AFightingMatchManager& Match, const FMatchStateSnapshot& Previous, bool bIsResimulating);
    void Flush(UFighterFeedbackComponent& Feedback);
    void Append(FCombatPresentationBus& Source);
    void Reset() { Pending.Reset(); }
    int32 NumPending() const { return Pending.Num(); }

private:
    TArray<FHitPresentationEvent, TInlineAllocator<64>> Pending;
};
