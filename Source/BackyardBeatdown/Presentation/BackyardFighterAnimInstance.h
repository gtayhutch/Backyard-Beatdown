#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "BackyardFighterAnimInstance.generated.h"

class UAnimSequenceBase;
class UBlendSpace;
struct FAnimInstanceProxy;

enum class EBackyardAction : uint8;
enum class EBackyardDodgeDirection : uint8;

struct FBackyardMotion
{
    EBackyardAction Action{};
    EBackyardDodgeDirection Direction{};
    float Contact = 0.f;
    float Extension = 0.f;
    float Side = 1.f;
    bool bLeftHand = false;
    bool bPack = false;
};

UCLASS(Transient)
class UBackyardFighterAnimInstance : public UAnimInstance
{
    GENERATED_BODY()

public:
    float GetGuardWeight() const;
    void SetBagPreview(UAnimSequenceBase* Idle)
    {
        CombatIdleClip = Idle;
        bBagPreview = true;
    }
    void SetFightMovement(const TArray<TObjectPtr<UAnimSequenceBase>>& Clips, UAnimSequenceBase* Fists)
    {
        FightMovement = Clips;
        FistPose = Fists;
    }
    void SetBaseAssets(UBlendSpace* InLocomotion, UAnimSequenceBase* InCombatIdle, UAnimSequenceBase* InGuard);
    void SetCrouchAssets(UAnimSequenceBase* InCrouchIdle, const TArray<UAnimSequenceBase*>& InCrouchDirections8);
    void SetMovementState(const FVector2D& InLocalVelocity, float InMaxSpeed, bool bInGuarding,
        bool bInCrouching = false, bool bInSprinting = false);
    void PlayAction(UAnimSequenceBase* InClip, float InDuration, float InElapsed,
        FBackyardMotion Motion, bool bLooping, float InBlendIn, float InBlendOut, bool bHoldAtEnd = false);
    void SetOpponentOffset(const FVector& Offset)
    {
        TargetDistance = Offset.Size2D();
        TargetLateral = FMath::Clamp(-Offset.Y, -18., 18.);
    }
    void ClearAction(float InBlendOut);
    void TriggerHitStop(float DurationSeconds, bool bShake);
    void ResetRuntimeState();

    UAnimSequenceBase* GetCombatIdleClip() const { return CombatIdleClip; }
    UBlendSpace* GetLocomotionBlendSpace() const { return LocomotionBlendSpace; }
    UAnimSequenceBase* GetGuardClip() const { return GuardClip; }

protected:
    FAnimInstanceProxy* CreateAnimInstanceProxy() override;
    void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;

private:
    friend struct FBackyardFighterAnimInstanceProxy;
    bool bBagPreview = false;

    UPROPERTY(Transient)
    TObjectPtr<UBlendSpace> LocomotionBlendSpace;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UAnimSequenceBase>> FightMovement;

    UPROPERTY(Transient)
    TObjectPtr<UAnimSequenceBase> FistPose;

    UPROPERTY(Transient)
    TObjectPtr<UAnimSequenceBase> CombatIdleClip;

    UPROPERTY(Transient)
    TObjectPtr<UAnimSequenceBase> GuardClip;

    UPROPERTY(Transient)
    TObjectPtr<UAnimSequenceBase> CrouchIdleClip;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UAnimSequenceBase>> CrouchDirectionClips;

    UPROPERTY(Transient)
    TObjectPtr<UAnimSequenceBase> QueuedActionClip;

    FVector2D TargetLocalVelocity = FVector2D::ZeroVector;
    float TargetDistance = 100.f;
    float TargetLateral = 0.f;
    float TargetMaxSpeed = 300.0f;
    bool bTargetGuarding = false;
    bool bTargetCrouching = false;
    bool bTargetSprinting = false;

    bool bHasPendingAction = false;
    float PendingDuration = 0.45f;
    float PendingElapsed = 0.0f;
    FBackyardMotion PendingMotion;
    bool bPendingLooping = false;
    bool bPendingHoldAtEnd = false;
    float PendingBlendIn = 0.08f;
    float PendingBlendOut = 0.16f;

    bool bHasPendingClear = false;
    float PendingClearBlendOut = 0.16f;

    bool bHasPendingHitStop = false;
    float PendingHitStopDuration = 0.0f;
    bool bPendingHitStopShake = false;

    bool bHasPendingReset = false;
};
