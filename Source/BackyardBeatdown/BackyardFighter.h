#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "BackyardFighter.generated.h"

class ABackyardGameState;
class UAnimationAsset;
class UAnimSequenceBase;
class UBlendSpace;
class USkeletalMesh;
class UChildActorComponent;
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
    Right,
    Forward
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

    UPROPERTY()
    uint8 ReactionVariant = 0;
};

USTRUCT()
struct FBackyardFighterArt
{
    GENERATED_BODY()

    UPROPERTY()
    TObjectPtr<USkeletalMesh> Mesh;

    UPROPERTY()
    TSubclassOf<AActor> ModularVisualClass;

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
    TObjectPtr<UAnimationAsset> CombatIdle;

    UPROPERTY()
    TArray<TObjectPtr<UAnimSequenceBase>> FightMovement;

    UPROPERTY()
    TObjectPtr<UAnimationAsset> ComboKick;

    UPROPERTY()
    TObjectPtr<UAnimationAsset> FistPose;

    UPROPERTY()
    TObjectPtr<UAnimationAsset> ComboStrike2;

    UPROPERTY()
    TObjectPtr<UAnimationAsset> ComboFinisher;

    UPROPERTY()
    TObjectPtr<UAnimationAsset> Signature;

    UPROPERTY()
    TObjectPtr<UAnimationAsset> Guard;

    UPROPERTY()
    TObjectPtr<UAnimationAsset> DodgeBack;

    UPROPERTY()
    TObjectPtr<UAnimationAsset> DodgeLeft;

    UPROPERTY()
    TObjectPtr<UAnimationAsset> DodgeRight;

    UPROPERTY()
    TObjectPtr<UAnimationAsset> DodgeForward;

    UPROPERTY()
    TObjectPtr<UAnimationAsset> DashForward;

    UPROPERTY()
    TObjectPtr<UAnimationAsset> CrouchIdle;

    UPROPERTY()
    TArray<TObjectPtr<UAnimationAsset>> CrouchDirections;

    UPROPERTY()
    TObjectPtr<UAnimationAsset> LightReaction;

    UPROPERTY()
    TObjectPtr<UAnimationAsset> HeavyReaction;

    UPROPERTY()
    TArray<TObjectPtr<UAnimationAsset>> LightReactions;

    UPROPERTY()
    TArray<TObjectPtr<UAnimationAsset>> HeavyReactions;

    UPROPERTY()
    TObjectPtr<UAnimationAsset> BlockReaction;

    UPROPERTY()
    TObjectPtr<UAnimationAsset> Fall;

    UPROPERTY()
    TArray<TObjectPtr<UAnimationAsset>> Falls;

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
    void BeginPlay() override;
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
    bool IsSprintHeld() const { return bSprintHeld; }
    bool IsSprinting() const
    {
        return bSprintHeld && !bCrouchHeld && !IsGuarding() && ActionState.Action == EBackyardAction::Idle;
    }
    bool IsCrouchHeld() const { return bCrouchHeld; }
    bool IsCrouching() const
    {
        return bCrouchHeld && ActionState.Action == EBackyardAction::Idle && !IsGuarding();
    }
    ABackyardFighter* GetOpponent() const;
    void ResetForRound(const FTransform& SpawnTransform, int32 FighterSlot);

    void LightStrike();
    void HeavyStrike();
    void Kick();
    void Dodge();
    void DodgeDirection(EBackyardDodgeDirection Direction);
    void GuardDown();
    void GuardUp();
    void SprintDown();
    void SprintUp();
    void CrouchDown();
    void CrouchUp();

private:
    void MoveRight(float Value);
    void MoveForward(float Value);
    bool CanFight() const;

    UFUNCTION(Server, Reliable)
    void ServerStartAction(EBackyardAction Action);

    UFUNCTION(Server, Reliable)
    void ServerSetGuard(bool bHeld);

    UFUNCTION(Server, Reliable)
    void ServerSetSprint(bool bHeld);

    UFUNCTION(Server, Reliable)
    void ServerSetCrouch(bool bHeld);

    UFUNCTION(Server, Reliable)
    void ServerDodge(EBackyardDodgeDirection Direction);

    UFUNCTION(NetMulticast, Unreliable)
    void PlayContactCue(bool bBlocked, bool bHeavy);

    void SetAction(EBackyardAction Action, double Now, double Duration,
        EBackyardDodgeDirection Direction = EBackyardDodgeDirection::Back, FName ComboStep = NAME_None,
        uint8 ReactionVariant = 0);
    void StopDodgeMovement();
    void ApplyCombatImpulse(const FVector& Velocity, float Duration);
    void StopCombatImpulse();
    void TriggerImpactFeel(bool bBlocked, bool bHeavy, bool bIsDefender);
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
    bool bSprintHeld = false;

    UPROPERTY(Replicated)
    bool bCrouchHeld = false;

    UPROPERTY(Replicated)
    FBackyardActionState ActionState;

    UPROPERTY(Replicated)
    FBackyardComboFeedback ComboFeedback;

    UPROPERTY()
    TArray<TObjectPtr<UObject>> PreloadedRosterAssets;

    UPROPERTY(Transient)
    TObjectPtr<UChildActorComponent> ModularVisual;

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
    uint16 CombatMotionId = 0;
    FVector DodgeStartPosition = FVector::ZeroVector;
    FName PresentedComboStep = NAME_None;
    EBackyardAction PresentedAction = EBackyardAction::Idle;
    FVector2D BlendInput = FVector2D::ZeroVector;
    FVector2D LastTapDir = FVector2D::ZeroVector;
    double LastTapTime = -10.0;
    bool bDoubleTapSprint = false;
    bool bExplicitSprintHeld = false;
    bool bWasMoveInputActive = false;
    uint8 NextReactionVariant = 0;
    const FRotator BaseMeshRotation = FRotator(0, -90, 0);
};
