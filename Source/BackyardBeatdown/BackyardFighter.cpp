#include "BackyardFighter.h"

#include "Animation/AnimSequenceBase.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/BlendSpace.h"
#include "BackyardCatalog.h"
#include "BackyardComboSettings.h"
#include "BackyardMatch.h"
#include "BackyardPlayer.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundWave.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    constexpr float WalkSpeed = 300;
    constexpr float GuardSpeed = 150;
    constexpr float StrikeSpeed = 90;
    constexpr float DodgeInvulnerability = 0.20f;
    constexpr float DodgeDuration = 0.42f;
    constexpr float DodgeTravelTime = 0.23f;
    constexpr float DodgeTravelSpeed = 540.0f;
    constexpr double FallTime = 0.72;
    constexpr double DownTime = 1.05;
    constexpr double GetUpTime = 0.95;
    constexpr double StrikeBufferTime = 0.12;

    bool IsStrike(EBackyardAction Action)
    {
        return Action == EBackyardAction::LightStrike || Action == EBackyardAction::HeavyStrike ||
            Action == EBackyardAction::Kick;
    }

    void LoadReactionAnimations(FBackyardFighterArt& Art, const TCHAR* Fighter)
    {
        const FString Folder = FString::Printf(TEXT("/Game/Characters/BackyardFighters/%s/Combat"), Fighter);
        const auto Load = [&Folder](const TCHAR* Name)
        {
            return LoadObject<UAnimSequenceBase>(nullptr, *FString::Printf(TEXT("%s/%s.%s"), *Folder, Name, Name));
        };
        Art.Guard = Load(TEXT("BB_Guard"));
        Art.DodgeBack = Load(TEXT("BB_DodgeBack"));
        Art.DodgeLeft = Load(TEXT("BB_DodgeLeft"));
        Art.DodgeRight = Load(TEXT("BB_DodgeRight"));
        Art.LightReaction = Load(TEXT("BB_LightReaction"));
        Art.HeavyReaction = Load(TEXT("BB_HeavyReaction"));
        Art.BlockReaction = Load(TEXT("BB_BlockReaction"));
        Art.Fall = Load(TEXT("BB_Knockdown"));
        Art.GetUp = Load(TEXT("BB_GetUp"));
        Art.Kick = Load(TEXT("BB_LowKick"));
        Art.Counter = Load(TEXT("MM_Attack_02"));
    }

    void LoadRosterArt(FBackyardFighterArt& Art, const TCHAR* Fighter, const TCHAR* Mesh)
    {
        Art.Mesh = LoadObject<USkeletalMesh>(nullptr, Mesh);
        const auto Path = [Fighter](const TCHAR* Name)
        {
            return FString::Printf(TEXT("/Game/Characters/BackyardFighters/%s/Animation/%s.%s"), Fighter, Name, Name);
        };
        Art.Locomotion = LoadObject<UBlendSpace>(nullptr, *Path(TEXT("BS_Idle_Walk_Run")));
        Art.LightStrike = LoadObject<UAnimSequenceBase>(nullptr, *Path(TEXT("MM_Attack_01")));
        Art.HeavyStrike = LoadObject<UAnimSequenceBase>(nullptr, *Path(TEXT("MM_ChargedAttack")));
        LoadReactionAnimations(Art, Fighter);
    }

    struct FStrike
    {
        double Startup;
        double Duration;
        float Range;
        int32 Damage;
        int32 Chip;
    };

    FStrike GetStrike(EBackyardAction Action, const FBackyardComboLink* Link)
    {
        if (Link)
        {
            return {Link->Startup, FMath::Max(Link->Duration, Link->Startup + 0.01), Link->Range,
                Link->Damage, Link->Chip};
        }
        static constexpr FStrike Light{0.18, 0.48, 155, 12, 0};
        static constexpr FStrike Heavy{0.36, 0.84, 170, 24, 5};
        static constexpr FStrike Kick{0.27, 0.69, 185, 16, 3};
        static constexpr FStrike Counter{0.13, 0.43, 168, 18, 0};
        switch (Action)
        {
            case EBackyardAction::HeavyStrike: return Heavy;
            case EBackyardAction::Kick: return Kick;
            case EBackyardAction::CounterStrike: return Counter;
            default: return Light;
        }
    }
}

ABackyardFighter::ABackyardFighter()
{
    PrimaryActorTick.bCanEverTick = true;
    SetNetUpdateFrequency(60);
    SetMinNetUpdateFrequency(30);
    GetCapsuleComponent()->InitCapsuleSize(36, 94);
    bUseControllerRotationYaw = false;

    UCharacterMovementComponent* Movement = GetCharacterMovement();
    Movement->bOrientRotationToMovement = false;
    Movement->MaxWalkSpeed = WalkSpeed;
    Movement->MaxAcceleration = 2200;
    Movement->BrakingDecelerationWalking = 1600;
    Movement->GroundFriction = 6;

    static ConstructorHelpers::FObjectFinder<USkeletalMesh> Survival(
        TEXT("/Game/Survival_Character/Meshes/SK_Survival_Character.SK_Survival_Character"));
    static ConstructorHelpers::FObjectFinder<UBlendSpace> Walk(
        TEXT("/Game/Characters/BackyardFighters/Survival/Animation/BS_Idle_Walk_Run.BS_Idle_Walk_Run"));
    static ConstructorHelpers::FObjectFinder<UAnimSequenceBase> Light(
        TEXT("/Game/Characters/BackyardFighters/Survival/Animation/MM_Attack_01.MM_Attack_01"));
    static ConstructorHelpers::FObjectFinder<UAnimSequenceBase> Heavy(
        TEXT("/Game/Characters/BackyardFighters/Survival/Animation/MM_ChargedAttack.MM_ChargedAttack"));
    static ConstructorHelpers::FObjectFinder<USkeletalMesh> Bubba(
        TEXT("/Game/Handyman/Meshes/Full_bodies/SK_Handyman_full_ver2.SK_Handyman_full_ver2"));
    static ConstructorHelpers::FObjectFinder<UBlendSpace> BubbaWalk(
        TEXT("/Game/Characters/BackyardFighters/Bubba/Animation/BS_Idle_Walk_Run.BS_Idle_Walk_Run"));
    static ConstructorHelpers::FObjectFinder<UAnimSequenceBase> BubbaLight(
        TEXT("/Game/Characters/BackyardFighters/Bubba/Animation/MM_Attack_01.MM_Attack_01"));
    static ConstructorHelpers::FObjectFinder<UAnimSequenceBase> BubbaHeavy(
        TEXT("/Game/Characters/BackyardFighters/Bubba/Animation/MM_ChargedAttack.MM_ChargedAttack"));
    FirstFighterArt.Mesh = Survival.Object;
    FirstFighterArt.Locomotion = Walk.Object;
    FirstFighterArt.LightStrike = Light.Object;
    FirstFighterArt.HeavyStrike = Heavy.Object;
    SecondFighterArt.Mesh = Bubba.Object;
    SecondFighterArt.Locomotion = BubbaWalk.Object;
    SecondFighterArt.LightStrike = BubbaLight.Object;
    SecondFighterArt.HeavyStrike = BubbaHeavy.Object;
    LoadReactionAnimations(FirstFighterArt, TEXT("Survival"));
    LoadReactionAnimations(SecondFighterArt, TEXT("Bubba"));
    LoadRosterArt(RangerArt, TEXT("Ranger"), TEXT("/Game/Man/Mesh/Full/SK_Man_Full_03.SK_Man_Full_03"));
    LoadRosterArt(ScoutArt, TEXT("Scout"), TEXT("/Game/Adventures_woman/Mesh/Adventures_woman/Mesh_UE5/Full/SK_UE5_Adventures_woman_Full_01.SK_UE5_Adventures_woman_Full_01"));
    static ConstructorHelpers::FObjectFinder<USoundWave> Impact(
        TEXT("/Game/Audio/Combat/SW_Impact.SW_Impact"));
    static ConstructorHelpers::FObjectFinder<USoundWave> GuardImpact(
        TEXT("/Game/Audio/Combat/SW_GuardImpact.SW_GuardImpact"));
    HitSound = Impact.Object;
    BlockSound = GuardImpact.Object;
    GetMesh()->SetSkeletalMeshAsset(FirstFighterArt.Mesh);
    GetMesh()->SetRelativeLocationAndRotation(FVector(0, 0, -94), BaseMeshRotation);
    GetMesh()->SetAnimationMode(EAnimationMode::AnimationSingleNode);
}

void ABackyardFighter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ABackyardFighter, Health);
    DOREPLIFETIME(ABackyardFighter, Slot);
    DOREPLIFETIME(ABackyardFighter, FighterIndex);
    DOREPLIFETIME(ABackyardFighter, CounterReadyUntil);
    DOREPLIFETIME(ABackyardFighter, bGuardHeld);
    DOREPLIFETIME(ABackyardFighter, ActionState);
    DOREPLIFETIME(ABackyardFighter, ComboFeedback);
}

void ABackyardFighter::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    Input->BindAxis("Right", this, &ABackyardFighter::MoveRight);
    Input->BindAxis("Forward", this, &ABackyardFighter::MoveForward);
    Input->BindAction("Light", IE_Pressed, this, &ABackyardFighter::LightStrike);
    Input->BindAction("Heavy", IE_Pressed, this, &ABackyardFighter::HeavyStrike);
    Input->BindAction("Kick", IE_Pressed, this, &ABackyardFighter::Kick);
    Input->BindAction("Guard", IE_Pressed, this, &ABackyardFighter::GuardDown);
    Input->BindAction("Guard", IE_Released, this, &ABackyardFighter::GuardUp);
    Input->BindAction("Dodge", IE_Pressed, this, &ABackyardFighter::Dodge);
}

void ABackyardFighter::MoveRight(float Value)
{
    if (!FMath::IsNearlyZero(Value) && CanFight())
    {
        AddMovementInput(FVector::ForwardVector, FMath::Clamp(Value, -1.0f, 1.0f));
    }
}

void ABackyardFighter::MoveForward(float Value)
{
    if (!FMath::IsNearlyZero(Value) && CanFight())
    {
        AddMovementInput(-FVector::RightVector, FMath::Clamp(Value, -1.0f, 1.0f));
    }
}

ABackyardFighter* ABackyardFighter::GetOpponent() const
{
    const ABackyardGameState* Match = GetWorld()->GetGameState<ABackyardGameState>();
    return Match && Slot != INDEX_NONE ? Match->FindFighter(1 - Slot) : nullptr;
}

bool ABackyardFighter::CanFight() const
{
    const ABackyardGameState* Match = GetWorld()->GetGameState<ABackyardGameState>();
    return (HasAuthority() || IsLocallyControlled()) && Health > 0 && Match && Match->IsFightActive();
}

void ABackyardFighter::SetFighterIndex(int32 Index)
{
    check(HasAuthority());
    FighterIndex = FMath::Clamp(Index, 0, BackyardCatalog::FighterCount - 1);
    ForceNetUpdate();
}

bool ABackyardFighter::IsCounterReady() const
{
    const ABackyardGameState* Match = GetWorld()->GetGameState<ABackyardGameState>();
    return Match && CounterReadyUntil > Match->GetServerWorldTimeSeconds();
}

bool ABackyardFighter::HasComboRoutes() const
{
    const UBackyardComboSettings* Settings = GetDefault<UBackyardComboSettings>();
    return Settings->Fighter == FName(BackyardCatalog::FighterNames[FighterIndex]) && !Settings->Links.IsEmpty();
}

void ABackyardFighter::ResetForRound(const FTransform& SpawnTransform, int32 FighterSlot)
{
    Slot = FighterSlot;
    Health = MaxHealth;
    bGuardHeld = false;
    bPendingStrike = false;
    QueuedStrike = EBackyardAction::Idle;
    QueuedCombo = NAME_None;
    ChainHits = 0;
    StrikeResult = EBackyardComboBreak::None;
    ComboFeedback = FBackyardComboFeedback{};
    bKnockedDownThisRound = false;
    StopDodgeMovement();
    NextDodgeAt = 0;
    CounterReadyUntil = 0;
    GuardStartedAt = -100;
    ActionState = FBackyardActionState{};
    GetCharacterMovement()->StopMovementImmediately();
    SetActorLocationAndRotation(SpawnTransform.GetLocation(), SpawnTransform.GetRotation(),
        false, nullptr, ETeleportType::TeleportPhysics);
    ForceNetUpdate();
}

void ABackyardFighter::LightStrike()
{
    if (CanFight())
    {
        ServerStartAction(EBackyardAction::LightStrike);
    }
}

void ABackyardFighter::HeavyStrike()
{
    if (CanFight() && !bGuardHeld)
    {
        ServerStartAction(EBackyardAction::HeavyStrike);
    }
}

void ABackyardFighter::Kick()
{
    if (CanFight() && !bGuardHeld)
    {
        ServerStartAction(EBackyardAction::Kick);
    }
}

void ABackyardFighter::Dodge()
{
    if (CanFight() && ActionState.Action == EBackyardAction::Idle)
    {
        const float LateralInput = IsPlayerControlled()
            ? FVector::DotProduct(GetLastMovementInputVector(), GetActorRightVector()) : 0;
        const EBackyardDodgeDirection Direction = LateralInput > 0.45f ? EBackyardDodgeDirection::Right
            : (LateralInput < -0.45f ? EBackyardDodgeDirection::Left : EBackyardDodgeDirection::Back);
        ServerDodge(Direction);
    }
}

void ABackyardFighter::GuardDown()
{
    if (CanFight())
    {
        ServerSetGuard(true);
    }
}

void ABackyardFighter::GuardUp()
{
    ServerSetGuard(false);
}

void ABackyardFighter::SetAction(EBackyardAction Action, double Now, double Duration,
    EBackyardDodgeDirection Direction, FName ComboStep)
{
    if (ActionState.Action == EBackyardAction::Dodge && Action != EBackyardAction::Dodge)
    {
        const float Travel = FVector::Dist2D(DodgeStartPosition, GetActorLocation());
        UE_LOG(LogTemp, Display, TEXT("Backyard Dodge Slot=%d Direction=%d Travel=%.1f"),
            Slot, static_cast<int32>(ActionState.DodgeDirection), Travel);
        StopDodgeMovement();
    }
    ActionState.Action = Action;
    ActionState.StartedAt = Now;
    ActionState.EndsAt = Now + Duration;
    ActionState.DodgeDirection = Direction;
    ActionState.ComboStep = ComboStep;
    ForceNetUpdate();
}

void ABackyardFighter::ServerStartAction_Implementation(EBackyardAction Action)
{
    if (!CanFight() || !IsStrike(Action))
    {
        return;
    }
    const double Now = GetWorld()->GetGameState<ABackyardGameState>()->GetServerWorldTimeSeconds();
    if (Action == EBackyardAction::LightStrike && Now < CounterReadyUntil &&
        (ActionState.Action == EBackyardAction::BlockRecoil || ActionState.Action == EBackyardAction::Idle))
    {
        Action = EBackyardAction::CounterStrike;
        CounterReadyUntil = 0;
        UE_LOG(LogTemp, Display, TEXT("Backyard counter started Slot=%d"), Slot);
    }
    else if (bGuardHeld)
    {
        return;
    }
    else if (ActionState.Action != EBackyardAction::Idle)
    {
        if (!TryQueueCombo(Action, Now) && QueuedCombo.IsNone() && IsStrike(ActionState.Action) &&
            ActionState.EndsAt - Now <= StrikeBufferTime)
        {
            QueuedStrike = Action;
        }
        return;
    }

    BeginStrike(Action, Now);
}

FName ABackyardFighter::GetComboNode() const
{
    return !ActionState.ComboStep.IsNone() ? ActionState.ComboStep :
        FName(StaticEnum<EBackyardAction>()->GetNameStringByValue(static_cast<int64>(ActionState.Action)));
}

void ABackyardFighter::BeginStrike(EBackyardAction Action, double Now, const FBackyardComboLink* Link)
{
    QueuedStrike = EBackyardAction::Idle;
    QueuedCombo = NAME_None;
    if (!Link)
    {
        ChainHits = 0;
    }
    StrikeResult = EBackyardComboBreak::None;
    const FStrike Strike = GetStrike(Action, Link);
    StrikeAt = Now + Strike.Startup;
    bPendingStrike = true;
    SetAction(Action, Now, Strike.Duration, EBackyardDodgeDirection::Back, Link ? Link->Step : NAME_None);
}

bool ABackyardFighter::TryQueueCombo(EBackyardAction Input, double Now)
{
    if (!HasComboRoutes())
    {
        return false;
    }
    const FBackyardComboLink* Link = GetDefault<UBackyardComboSettings>()->FindLink(GetComboNode(), Input);
    if (!Link)
    {
        return false;
    }
    if (StrikeResult != EBackyardComboBreak::None)
    {
        SetComboFeedback(StrikeResult, Now);
        return true;
    }
    if (Now > StrikeAt + Link->LatestInputAfterHit)
    {
        if (QueuedCombo.IsNone())
        {
            SetComboFeedback(EBackyardComboBreak::TooLate, Now);
        }
        return true;
    }

    QueuedStrike = EBackyardAction::Idle;
    QueuedCombo = Link->Step;
    return true;
}

bool ABackyardFighter::TryStartCombo(double Now)
{
    if (QueuedCombo.IsNone() || bPendingStrike)
    {
        return false;
    }
    const FBackyardComboLink* Link = GetDefault<UBackyardComboSettings>()->FindStep(QueuedCombo);
    if (!CanFight() || bGuardHeld || ChainHits == 0 || !Link)
    {
        QueuedCombo = NAME_None;
        return false;
    }
    if (Now < StrikeAt + Link->DelayAfterHit)
    {
        return false;
    }
    BeginStrike(Link->Input, Now, Link);
    return true;
}

void ABackyardFighter::SetComboFeedback(EBackyardComboBreak Reason, double Now)
{
    ComboFeedback.Hits = ChainHits;
    ComboFeedback.Step = ActionState.ComboStep;
    ComboFeedback.Break = Reason;
    ComboFeedback.VisibleUntil = Now + 1.15;
    UE_LOG(LogTemp, Display, TEXT("Backyard Combo Slot=%d Step=%s Hits=%d Result=%s"),
        Slot, *ComboFeedback.Step.ToString(), ChainHits,
        *StaticEnum<EBackyardComboBreak>()->GetNameStringByValue(static_cast<int64>(Reason)));
    ForceNetUpdate();
}

void ABackyardFighter::ServerDodge_Implementation(EBackyardDodgeDirection Direction)
{
    const ABackyardGameState* Match = GetWorld()->GetGameState<ABackyardGameState>();
    if (!CanFight() || ActionState.Action != EBackyardAction::Idle)
    {
        return;
    }
    const double Now = Match->GetServerWorldTimeSeconds();
    if (Now < NextDodgeAt)
    {
        return;
    }

    FVector TravelDirection;
    switch (Direction)
    {
        case EBackyardDodgeDirection::Back: TravelDirection = -GetActorForwardVector(); break;
        case EBackyardDodgeDirection::Left: TravelDirection = -GetActorRightVector(); break;
        case EBackyardDodgeDirection::Right: TravelDirection = GetActorRightVector(); break;
        default: return;
    }

    const TSharedPtr<FRootMotionSource_ConstantForce> Travel = MakeShared<FRootMotionSource_ConstantForce>();
    Travel->InstanceName = TEXT("BackyardDodge");
    Travel->AccumulateMode = ERootMotionAccumulateMode::Override;
    Travel->Priority = 100;
    Travel->Force = TravelDirection * DodgeTravelSpeed;
    Travel->Duration = DodgeTravelTime;
    Travel->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::SetVelocity;
    Travel->FinishVelocityParams.SetVelocity = FVector::ZeroVector;
    DodgeMotionId = GetCharacterMovement()->ApplyRootMotionSource(Travel);
    if (DodgeMotionId != 0)
    {
        DodgeStartPosition = GetActorLocation();
        NextDodgeAt = Now + 0.8;
        SetAction(EBackyardAction::Dodge, Now, DodgeDuration, Direction);
    }
}

void ABackyardFighter::StopDodgeMovement()
{
    if (DodgeMotionId != 0)
    {
        GetCharacterMovement()->RemoveRootMotionSourceByID(DodgeMotionId);
        DodgeMotionId = 0;
    }
}

void ABackyardFighter::ServerSetGuard_Implementation(bool bHeld)
{
    if (!bHeld || CanFight())
    {
        if (bHeld && !bGuardHeld)
        {
            GuardStartedAt = GetWorld()->GetGameState<ABackyardGameState>()->GetServerWorldTimeSeconds();
            QueuedStrike = EBackyardAction::Idle;
            if (!QueuedCombo.IsNone())
            {
                SetComboFeedback(EBackyardComboBreak::Interrupted, GuardStartedAt);
                QueuedCombo = NAME_None;
            }
        }
        bGuardHeld = bHeld;
        ForceNetUpdate();
    }
}

void ABackyardFighter::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const ABackyardGameState* Match = GetWorld()->GetGameState<ABackyardGameState>();
    if (!Match)
    {
        return;
    }
    const double Now = Match->GetServerWorldTimeSeconds();
    if (HasAuthority())
    {
        if (bPendingStrike && Now >= StrikeAt)
        {
            bPendingStrike = false;
            if (CanFight())
            {
                StrikeResult = ResolveStrike();
                const bool bComboStrike = !ActionState.ComboStep.IsNone() ||
                    (HasComboRoutes() && GetDefault<UBackyardComboSettings>()->GetRequiredHitStun(GetComboNode()) > 0);
                if (bComboStrike)
                {
                    if (StrikeResult == EBackyardComboBreak::None)
                    {
                        if (++ChainHits >= 2)
                        {
                            SetComboFeedback(StrikeResult, Now);
                        }
                    }
                    else
                    {
                        if (!QueuedCombo.IsNone() || !ActionState.ComboStep.IsNone())
                        {
                            SetComboFeedback(StrikeResult, Now);
                        }
                        ChainHits = 0;
                        QueuedCombo = NAME_None;
                    }
                }
            }
        }
        if (!TryStartCombo(Now) && ActionState.Action != EBackyardAction::Idle &&
            ActionState.Action != EBackyardAction::Knockout && Now >= ActionState.EndsAt)
        {
            if (ActionState.Action == EBackyardAction::Knockdown)
            {
                UE_LOG(LogTemp, Display, TEXT("Backyard GetUp Slot=%d"), Slot);
                SetAction(EBackyardAction::GetUp, Now, GetUpTime);
            }
            else
            {
                SetAction(EBackyardAction::Idle, Now, 0);
                const EBackyardAction Next = QueuedStrike;
                QueuedStrike = EBackyardAction::Idle;
                QueuedCombo = NAME_None;
                if (Next != EBackyardAction::Idle)
                {
                    ServerStartAction_Implementation(Next);
                }
            }
        }
    }

    if ((HasAuthority() || IsLocallyControlled()) && CanFight() &&
        ActionState.Action == EBackyardAction::Idle)
    {
        if (const ABackyardFighter* Opponent = GetOpponent())
        {
            const FVector Direction = (Opponent->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
            if (!Direction.IsNearlyZero())
            {
                const FRotator Facing(0, Direction.Rotation().Yaw, 0);
                SetActorRotation(FMath::RInterpTo(GetActorRotation(), Facing, DeltaSeconds, 22));
            }
        }
    }

    float MaxSpeed = 0;
    if (CanFight())
    {
        switch (ActionState.Action)
        {
            case EBackyardAction::Idle: MaxSpeed = IsGuarding() ? GuardSpeed : WalkSpeed; break;
            case EBackyardAction::LightStrike:
            case EBackyardAction::HeavyStrike:
            case EBackyardAction::Kick:
            case EBackyardAction::CounterStrike: MaxSpeed = StrikeSpeed; break;
            default: break;
        }
    }
    GetCharacterMovement()->MaxWalkSpeed = MaxSpeed;
    if (GetNetMode() != NM_DedicatedServer)
    {
        UpdatePresentation(DeltaSeconds);
    }
}

EBackyardComboBreak ABackyardFighter::ResolveStrike()
{
    ABackyardFighter* Opponent = GetOpponent();
    if (!Opponent)
    {
        return EBackyardComboBreak::Missed;
    }

    const FVector Separation = Opponent->GetActorLocation() - GetActorLocation();
    const UBackyardComboSettings* Settings = GetDefault<UBackyardComboSettings>();
    const FStrike Strike = GetStrike(ActionState.Action, Settings->FindStep(ActionState.ComboStep));
    const float Facing = FVector::DotProduct(GetActorForwardVector(), Separation.GetSafeNormal2D());
    if (Separation.SizeSquared2D() > FMath::Square(Strike.Range) ||
        FMath::Abs(Separation.Z) > 65 || Facing < 0.55f)
    {
        UE_LOG(LogTemp, Display, TEXT("Backyard Strike=%d Target=%d Outcome=miss"),
            Slot, Opponent->Slot);
        return EBackyardComboBreak::Missed;
    }
    const double HitStun = HasComboRoutes() ? Settings->GetRequiredHitStun(GetComboNode()) : 0.0;
    const EBackyardComboBreak Result = Opponent->ReceiveStrike(Strike.Damage, Strike.Chip, HitStun, *this);
    if (ActionState.Action == EBackyardAction::Kick &&
        (Result == EBackyardComboBreak::None || Result == EBackyardComboBreak::Blocked))
    {
        UE_LOG(LogTemp, Display, TEXT("Backyard kick contact Slot=%d"), Slot);
    }
    return Result;
}

EBackyardComboBreak ABackyardFighter::ReceiveStrike(int32 Damage, int32 ChipDamage, double RequiredHitStun,
    ABackyardFighter& Source)
{
    const double Now = GetWorld()->GetGameState<ABackyardGameState>()->GetServerWorldTimeSeconds();
    if (ActionState.Action == EBackyardAction::Dodge && Now - ActionState.StartedAt < DodgeInvulnerability)
    {
        UE_LOG(LogTemp, Display, TEXT("Backyard Strike=%d Target=%d Outcome=dodged"), Source.Slot, Slot);
        return EBackyardComboBreak::Dodged;
    }
    if (ActionState.Action == EBackyardAction::Knockdown ||
        ActionState.Action == EBackyardAction::GetUp || ActionState.Action == EBackyardAction::Knockout)
    {
        return EBackyardComboBreak::Missed;
    }

    const bool bBlocked = IsGuarding();
    const bool bHeavy = Damage >= 20;
    QueuedStrike = EBackyardAction::Idle;
    if (!QueuedCombo.IsNone() || (!ActionState.ComboStep.IsNone() && bPendingStrike))
    {
        SetComboFeedback(EBackyardComboBreak::Interrupted, Now);
    }
    QueuedCombo = NAME_None;
    ChainHits = 0;
    Health = FMath::Max(0, Health - (bBlocked ? ChipDamage : Damage));
    PlayContactCue(bBlocked, bHeavy);
    UE_LOG(LogTemp, Display, TEXT("Backyard Strike=%d Target=%d Outcome=%s Health=%d"),
        Source.Slot, Slot, bBlocked ? TEXT("blocked") : TEXT("hit"), Health);
    if (Health == 0)
    {
        bPendingStrike = false;
        SetAction(EBackyardAction::Knockout, Now, FallTime);
        GetWorld()->GetAuthGameMode<ABackyardGameMode>()->FinishRound(Source.Slot);
    }
    else if (bBlocked)
    {
        if (Now - GuardStartedAt <= 0.20)
        {
            CounterReadyUntil = Now + 0.43;
        }
        SetAction(EBackyardAction::BlockRecoil, Now, bHeavy ? 0.26 : 0.17);
    }
    else
    {
        bPendingStrike = false;
        CounterReadyUntil = 0;
        if (bHeavy && Health <= 52 && !bKnockedDownThisRound)
        {
            bKnockedDownThisRound = true;
            UE_LOG(LogTemp, Display, TEXT("Backyard Knockdown Slot=%d"), Slot);
            SetAction(EBackyardAction::Knockdown, Now, DownTime);
        }
        else
        {
            SetAction(bHeavy ? EBackyardAction::HeavyHitStun : EBackyardAction::HitStun,
                Now, FMath::Max(bHeavy ? 0.38 : 0.24, RequiredHitStun));
        }
    }
    ForceNetUpdate();
    return bBlocked ? EBackyardComboBreak::Blocked : EBackyardComboBreak::None;
}

void ABackyardFighter::PlayContactCue_Implementation(bool bBlocked, bool bHeavy)
{
    if (USoundBase* Sound = bBlocked ? BlockSound.Get() : HitSound.Get())
    {
        const FVector ImpactLocation = GetActorLocation() + FVector(0, 0, 30);
        UGameplayStatics::PlaySoundAtLocation(this, Sound, ImpactLocation,
            bHeavy ? 0.95f : 0.70f, bHeavy ? 0.90f : 1.05f);
    }
}

const FBackyardFighterArt& ABackyardFighter::GetFighterArt(int32 Index) const
{
    const FBackyardFighterArt* Roster[] = {&FirstFighterArt, &SecondFighterArt, &RangerArt, &ScoutArt};
    static_assert(UE_ARRAY_COUNT(Roster) == BackyardCatalog::FighterCount);
    return *Roster[FMath::Clamp(Index, 0, BackyardCatalog::FighterCount - 1)];
}

void ABackyardFighter::UpdatePresentation(float DeltaSeconds)
{
    USkeletalMeshComponent* Body = GetMesh();
    const FBackyardFighterArt& Art = GetFighterArt(FighterIndex);
    if (FighterIndex != PresentedFighter)
    {
        if (Body->GetSkeletalMeshAsset() != Art.Mesh)
        {
            Body->SetSkeletalMeshAsset(Art.Mesh);
        }
        PresentedFighter = FighterIndex;
        UE_LOG(LogTemp, Display, TEXT("Backyard fighter slot %d: %s"), Slot, *GetNameSafe(Art.Mesh));
    }

    const ABackyardGameState* Match = GetWorld()->GetGameState<ABackyardGameState>();
    const double Elapsed = FMath::Max(0.0, Match->GetServerWorldTimeSeconds() - ActionState.StartedAt);
    UAnimationAsset* DesiredAnimation = IsGuarding() && GetVelocity().SizeSquared2D() < FMath::Square(18.0f)
        ? Art.Guard.Get() : Art.Locomotion.Get();
    switch (ActionState.Action)
    {
        case EBackyardAction::LightStrike:
            DesiredAnimation = ActionState.ComboStep.IsNone() ? Art.LightStrike : Art.Counter;
            break;
        case EBackyardAction::HeavyStrike: DesiredAnimation = Art.HeavyStrike; break;
        case EBackyardAction::Kick: DesiredAnimation = Art.Kick; break;
        case EBackyardAction::CounterStrike: DesiredAnimation = Art.Counter; break;
        case EBackyardAction::Dodge:
            switch (ActionState.DodgeDirection)
            {
                case EBackyardDodgeDirection::Back: DesiredAnimation = Art.DodgeBack; break;
                case EBackyardDodgeDirection::Left: DesiredAnimation = Art.DodgeLeft; break;
                case EBackyardDodgeDirection::Right: DesiredAnimation = Art.DodgeRight; break;
            }
            break;
        case EBackyardAction::HitStun: DesiredAnimation = Art.LightReaction; break;
        case EBackyardAction::HeavyHitStun: DesiredAnimation = Art.HeavyReaction; break;
        case EBackyardAction::BlockRecoil: DesiredAnimation = Art.BlockReaction; break;
        case EBackyardAction::Knockdown:
        case EBackyardAction::Knockout: DesiredAnimation = Art.Fall; break;
        case EBackyardAction::GetUp: DesiredAnimation = Art.GetUp; break;
        default: break;
    }
    if (!DesiredAnimation)
    {
        DesiredAnimation = Art.Locomotion;
    }

    UAnimSingleNodeInstance* Playback = Body->GetSingleNodeInstance();
    const bool bLooping = DesiredAnimation == Art.Locomotion || DesiredAnimation == Art.Guard;
    if (DesiredAnimation && (!Playback || Playback->GetCurrentAsset() != DesiredAnimation ||
        (!bLooping && PresentedActionStart != ActionState.StartedAt)))
    {
        Body->PlayAnimation(DesiredAnimation, bLooping);
        Playback = Body->GetSingleNodeInstance();
        PresentedActionStart = ActionState.StartedAt;
        if (const UAnimSequenceBase* Sequence = Cast<UAnimSequenceBase>(DesiredAnimation);
            Sequence && Playback && !bLooping)
        {
            const double Duration = DesiredAnimation == Art.Fall
                ? FallTime : FMath::Max(0.01, ActionState.EndsAt - ActionState.StartedAt);
            const float Rate = Sequence->GetPlayLength() / Duration;
            Playback->SetPlayRate(Rate);
            Playback->SetPosition(FMath::Min(float(Elapsed * Rate), Sequence->GetPlayLength()), false);
        }
    }
    if (Playback && Art.Locomotion && DesiredAnimation == Art.Locomotion)
    {
        const FVector Velocity = GetActorRotation().UnrotateVector(GetVelocity());
        const float Speed = Velocity.Size2D();
        const FBlendParameter& DirectionAxis = Art.Locomotion->GetBlendParameter(0);
        const bool bDirectionFirst = DirectionAxis.DisplayName.Contains(TEXT("Direction"));
        const float Direction = FMath::RadiansToDegrees(FMath::Atan2(Velocity.Y, Velocity.X));
        const FVector2D Target(bDirectionFirst ? Direction : Speed, bDirectionFirst ? Speed : Direction);
        BlendInput = FMath::Vector2DInterpTo(BlendInput, Target, DeltaSeconds, 12);
        Playback->SetBlendSpacePosition(FVector(BlendInput.X, BlendInput.Y, 0));
    }
}
