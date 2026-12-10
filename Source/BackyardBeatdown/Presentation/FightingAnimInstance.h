#pragma once

#include "Animation/AnimInstance.h"
#include "Engine/DataAsset.h"
#include "../SimCore/Combat/FighterStateTypes.h"
#include "../SimCore/Combat/GroundStateTypes.h"
#include "FightingAnimInstance.generated.h"

class UAnimSequence;
class UFighterMovesetDataAsset;
struct FFighterSimState;

UCLASS(BlueprintType)
class BACKYARDBEATDOWN_API UFighterAnimSetDataAsset : public UDataAsset
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere, Category="Animation")
    TMap<EFighterState, TObjectPtr<UAnimSequence>> StateAnimations;

    UPROPERTY(EditAnywhere, Category="Animation")
    TMap<EGroundedOrientation, TObjectPtr<UAnimSequence>> GroundAnimations;

    UPROPERTY(EditAnywhere, Category="Animation")
    TMap<EWakeupOption, TObjectPtr<UAnimSequence>> WakeupAnimations;

    UPROPERTY(EditAnywhere, Category="Animation")
    TMap<int32, TObjectPtr<UAnimSequence>> MoveAnimations;

    UPROPERTY(EditAnywhere, Category="Animation")
    TMap<int32, TObjectPtr<UAnimSequence>> ThrowAnimations;
};

UCLASS(Transient, Blueprintable)
class BACKYARDBEATDOWN_API UFightingAnimInstance : public UAnimInstance
{
    GENERATED_BODY()

public:
    UFightingAnimInstance();
    void NativeInitializeAnimation() override;
    void UpdateFromSnapshot(const FFighterSimState& Fighter, const UFighterAnimSetDataAsset* AnimSet,
        const UFighterMovesetDataAsset* Moveset, int32 ThrowID, bool bSnapPose);

    UPROPERTY(BlueprintReadOnly, Category="Simulation")
    TObjectPtr<UAnimSequence> TargetSequence;

    UPROPERTY(BlueprintReadOnly, Category="Simulation")
    float ExplicitAnimTime = 0.0f;

    UPROPERTY(BlueprintReadOnly, Category="Simulation")
    EFighterState CurrentState = EFighterState::Idle;

    UPROPERTY(BlueprintReadOnly, Category="Simulation")
    int32 StateFrame = 0;

    UPROPERTY(BlueprintReadOnly, Category="Simulation")
    int32 ActiveMoveID = -1;

    UPROPERTY(BlueprintReadOnly, Category="Simulation")
    EGroundedOrientation GroundOrientation = EGroundedOrientation::FaceUpFeetToward;

    UPROPERTY(BlueprintReadOnly, Category="Simulation")
    EWakeupOption ActiveWakeupOption = EWakeupOption::None;

    UPROPERTY(BlueprintReadOnly, Category="Simulation")
    bool bIsBackturned = false;

    bool ConsumePoseSnap();
    bool IgnoresEngineRootMotion() const { return RootMotionMode == ERootMotionMode::IgnoreRootMotion; }

protected:
    FAnimInstanceProxy* CreateAnimInstanceProxy() override;
    void DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) override;

private:
    bool bSnapOnNextEvaluation = true;
};
