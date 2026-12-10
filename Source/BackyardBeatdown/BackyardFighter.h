#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "BackyardFighter.generated.h"

class ABackyardGameState;
class UAnimationAsset;
class UBlendSpace;
class USkeletalMesh;
class USoundBase;
struct FBackyardComboLink;

UENUM()
enum class EBackyardAction : uint8
{
    Idle,
    LightStrike,
    HeavyStrike,
    Kick,
    CounterStrike,
    Dodge,
    HitStun,
    HeavyHitStun,
    BlockRecoil,
    Knockdown,
    GetUp,
    Knockout
};

UENUM()
enum class EBackyardDodgeDirection : uint8
{
    Back,
    Left,
    Right
};

UENUM()
enum class EBackyardComboBreak : uint8
{
    None,
    Blocked,
    Missed,
    Dodged,
    Interrupted,
    TooLate
};

USTRUCT()
struct FBackyardComboFeedback
{
    GENERATED_BODY()

    UPROPERTY()
    int32 Hits = 0;

    UPROPERTY()
    FName Step;

    UPROPERTY()
    EBackyardComboBreak Break = EBackyardComboBreak::None;

    UPROPERTY()
    double VisibleUntil = 0;
};

USTRUCT()
struct FBackyardActionState
{
    GENERATED_BODY()

    UPROPERTY()
    EBackyardAction Action = EBackyardAction::Idle;

    UPROPERTY()
    double StartedAt = 0;

    UPROPERTY()
    double EndsAt = 0;

    UPROPERTY()
    EBackyardDodgeDirection DodgeDirection = EBackyardDodgeDirection::Back;

    UPROPERTY()
    FName ComboStep;
};

USTRUCT()
struct FBackyardFighterArt
{
    GENERATED_BODY()

    UPROPERTY()
    TObjectPtr<USkeletalMesh> Mesh;

    UPROPERTY()
    TObjectPtr<UBlendSpace> Locomotion;

    UPROPERTY()
    TObjectPtr<UAnimationAsset> LightStrike;

    UPROPERTY()
    TObjectPtr<UAnimationAsset> HeavyStrike;

    UPROPERTY()
    TObjectPtr<UAnimationAsset> Kick;

    UPROPERTY()
    TObjectPtr<UAnimationAsset> Counter;

    UPROPERTY()
    TObjectPtr<UAnimationAsset> Guard;

    UPROPERTY()
    TObjectPtr<UAnimationAsset> DodgeBack;

    UPROPERTY()
    TObjectPtr<UAnimationAsset> DodgeLeft;

    UPROPERTY()
    TObjectPtr<UAnimationAsset> DodgeRight;

    UPROPERTY()
    TObjectPtr<UAnimationAsset> LightReaction;

    UPROPERTY()
    TObjectPtr<UAnimationAsset> HeavyReaction;

    UPROPERTY()
    TObjectPtr<UAnimationAsset> BlockReaction;

    UPROPERTY()
    TObjectPtr<UAnimationAsset> Fall;

    UPROPERTY()
    TObjectPtr<UAnimationAsset> GetUp;
};

UCLASS()
class ABackyardFighter : public ACharacter
{
    GENERATED_BODY()

public:
    static constexpr int32 MaxHealth = 100;

    ABackyardFighter();
    void Tick(float DeltaSeconds) override;
    void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
    void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

    int32 GetHealth() const { return Health; }
    int32 GetSlot() const { return Slot; }
    int32 GetFighterIndex() const { return FighterIndex; }
    const FBackyardFighterArt& GetFighterArt(int32 Index) const;
    void SetFighterIndex(int32 Index);
    bool IsCounterReady() const;
    bool HasComboRoutes() const;
    const FBackyardComboFeedback& GetComboFeedback() const { return ComboFeedback; }
    const FBackyardActionState& GetAction() const { return ActionState; }
    bool IsGuardHeld() const { return bGuardHeld; }
    bool IsGuarding() const
    {
        return bGuardHeld && (ActionState.Action == EBackyardAction::Idle ||
            ActionState.Action == EBackyardAction::BlockRecoil);
    }
    ABackyardFighter* GetOpponent() const;
    void ResetForRound(const FTransform& SpawnTransform, int32 FighterSlot);

    void LightStrike();
    void HeavyStrike();
    void Kick();
    void Dodge();
    void GuardDown();
    void GuardUp();

private:
    void MoveRight(float Value);
    void MoveForward(float Value);
    bool CanFight() const;

    UFUNCTION(Server, Reliable)
    void ServerStartAction(EBackyardAction Action);

    UFUNCTION(Server, Reliable)
    void ServerSetGuard(bool bHeld);

    UFUNCTION(Server, Reliable)
    void ServerDodge(EBackyardDodgeDirection Direction);

    UFUNCTION(NetMulticast, Unreliable)
    void PlayContactCue(bool bBlocked, bool bHeavy);

    void SetAction(EBackyardAction Action, double Now, double Duration,
        EBackyardDodgeDirection Direction = EBackyardDodgeDirection::Back, FName ComboStep = NAME_None);
    void StopDodgeMovement();
    FName GetComboNode() const;
    void BeginStrike(EBackyardAction Action, double Now, const FBackyardComboLink* Link = nullptr);
    bool TryQueueCombo(EBackyardAction Input, double Now);
    bool TryStartCombo(double Now);
    void SetComboFeedback(EBackyardComboBreak Reason, double Now);
    EBackyardComboBreak ResolveStrike();
    EBackyardComboBreak ReceiveStrike(int32 Damage, int32 ChipDamage, double RequiredHitStun,
        ABackyardFighter& Source);
    void UpdatePresentation(float DeltaSeconds);

    UPROPERTY(Replicated)
    int32 Health = MaxHealth;

    UPROPERTY(Replicated)
    int32 Slot = INDEX_NONE;

    UPROPERTY(Replicated)
    int32 FighterIndex = 0;

    UPROPERTY(Replicated)
    double CounterReadyUntil = 0;

    UPROPERTY(Replicated)
    bool bGuardHeld = false;

    UPROPERTY(Replicated)
    FBackyardActionState ActionState;

    UPROPERTY(Replicated)
    FBackyardComboFeedback ComboFeedback;

    UPROPERTY()
    FBackyardFighterArt FirstFighterArt;

    UPROPERTY()
    FBackyardFighterArt SecondFighterArt;

    UPROPERTY()
    FBackyardFighterArt RangerArt;

    UPROPERTY()
    FBackyardFighterArt ScoutArt;

    UPROPERTY()
    TObjectPtr<USoundBase> HitSound;

    UPROPERTY()
    TObjectPtr<USoundBase> BlockSound;

    int32 PresentedFighter = INDEX_NONE;
    double PresentedActionStart = -1;
    bool bPendingStrike = false;
    bool bKnockedDownThisRound = false;
    EBackyardAction QueuedStrike = EBackyardAction::Idle;
    FName QueuedCombo;
    int32 ChainHits = 0;
    EBackyardComboBreak StrikeResult = EBackyardComboBreak::None;
    double StrikeAt = 0;
    double NextDodgeAt = 0;
    double GuardStartedAt = -100;
    uint16 DodgeMotionId = 0;
    FVector DodgeStartPosition = FVector::ZeroVector;
    FVector2D BlendInput = FVector2D::ZeroVector;
    const FRotator BaseMeshRotation = FRotator(0, -90, 0);
};
