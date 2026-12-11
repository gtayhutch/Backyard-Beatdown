#include "BackyardFighter.h"

#include "Animation/AnimSequenceBase.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/BlendSpace.h"
#include "BackyardCatalog.h"
#include "BackyardComboSettings.h"
#include "BackyardMatch.h"
#include "BackyardPlayer.h"
#include "Components/CapsuleComponent.h"
#include "Components/ChildActorComponent.h"
#include "Components/InputComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "Presentation/BackyardFighterAnimInstance.h"
#include "Presentation/FighterModularVisual.h"
#include "Presentation/CombatFaceAnimInstance.h"
#include "Sound/SoundWave.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/GCObject.h"

namespace
{
    constexpr float WalkSpeed = 295;
    constexpr float RunSpeed = 550;
    constexpr float CrouchSpeed = 165;
    constexpr float GuardSpeed = 155;
    constexpr float StrikeSpeed = 95;
    constexpr float DodgeInvulnerability = 0.28f;
    constexpr float DodgeDuration = 0.54f;
    constexpr float DodgeTravelTime = 0.34f;
    constexpr float DodgeTravelSpeed = 610.0f;
    constexpr double FallTime = 0.72;
    constexpr double DownTime = 1.05;
    constexpr double GetUpTime = 0.95;
    constexpr double StrikeBufferTime = 0.12;
    constexpr double DoubleTapWindow = 0.26;

    bool IsStrike(EBackyardAction Action)
    {
        return Action == EBackyardAction::LightStrike || Action == EBackyardAction::HeavyStrike ||
            Action == EBackyardAction::Kick;
    }

    void AppendValidAnim(TArray<TObjectPtr<UAnimationAsset>>& Out, UAnimationAsset* Clip)
    {
        if (Clip)
        {
            Out.Add(Clip);
        }
    }

    UAnimationAsset* PickVariantClip(const TArray<TObjectPtr<UAnimationAsset>>& Pool, UAnimationAsset* Fallback,
        uint8 Variant)
    {
        if (!Pool.IsEmpty())
        {
            if (UAnimationAsset* Chosen = Pool[Variant % Pool.Num()].Get())
            {
                return Chosen;
            }
        }
        return Fallback;
    }

    void LoadReactionAnimations(FBackyardFighterArt& Art, const TCHAR* Fighter, const TCHAR* Directory = TEXT("Combat"))
    {
        const FString Folder = FString::Printf(TEXT("/Game/Characters/BackyardFighters/%s/%s"), Fighter, Directory);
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
        if (!Art.Counter)
        {
            Art.Counter = Load(TEXT("MM_Attack_02"));
        }
    }

    void LoadFluidCombatClips(FBackyardFighterArt& Art, const TCHAR* FluidFighter, bool bDirectDemo = false)
    {
        const auto LoadFluid = [FluidFighter](const TCHAR* Name)
        {
            return LoadObject<UAnimSequenceBase>(nullptr, *FString::Printf(
                TEXT("/Game/Characters/BackyardFighters/%s/FluidCombat/%s.%s"), FluidFighter, Name, Name));
        };
        // Start in the balanced opening stance of the unarmed punch.
        Art.CombatIdle = Art.LightStrike;
        if (UAnimSequenceBase* CrouchIdleClip = LoadFluid(TEXT("anim_Crouch_Idle")))
        {
            Art.CrouchIdle = CrouchIdleClip;
        }
        static const TCHAR* CrouchDirNames[8] = {
            TEXT("anim_Crouch_Fwd_Loop"),
            TEXT("anim_Crouch_Fwd_Right_Loop"),
            TEXT("anim_Crouch_Right_Loop"),
            TEXT("anim_Crouch_Bwd_Right_Loop"),
            TEXT("anim_Crouch_Bwd_Loop"),
            TEXT("anim_Crouch_Bwd_Left_Loop"),
            TEXT("anim_Crouch_Left_Loop"),
            TEXT("anim_Crouch_Fwd_Left_Loop"),
        };
        Art.CrouchDirections.SetNumZeroed(8);
        for (int32 i = 0; i < 8; ++i)
        {
            Art.CrouchDirections[i] = LoadFluid(CrouchDirNames[i]);
        }

        // Keep evasions on the feet. The dash and roll assets contain full-body flips.
        Art.DodgeForward = Art.DodgeBack;

        Art.LightReactions.Reset();
        Art.HeavyReactions.Reset();
        Art.Falls.Reset();

        if (bDirectDemo)
        {
            const auto LoadDemo = [](const TCHAR* SubPath)
            {
                return LoadObject<UAnimSequenceBase>(nullptr, SubPath);
            };
            Art.ComboStrike2 = LoadDemo(
                TEXT("/Game/DEMO/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_02.MM_Attack_02"));
            Art.ComboFinisher = LoadDemo(
                TEXT("/Game/DEMO/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_03.MM_Attack_03"));
            if (UAnimSequenceBase* Death = LoadDemo(
                TEXT("/Game/DEMO/Characters/Mannequins/Anims/Death/MM_Death_Front_01.MM_Death_Front_01")))
            {
                Art.Fall = Death;
                Art.Falls.Add(Death);
            }
            AppendValidAnim(Art.Falls, LoadDemo(
                TEXT("/Game/DEMO/Characters/Mannequins/Anims/Death/MM_Death_Front_02.MM_Death_Front_02")));
            AppendValidAnim(Art.Falls, LoadDemo(
                TEXT("/Game/DEMO/Characters/Mannequins/Anims/Death/MM_Death_Front_03.MM_Death_Front_03")));
            AppendValidAnim(Art.Falls, LoadDemo(
                TEXT("/Game/DEMO/Characters/Mannequins/Anims/Death/MM_Death_Left_01.MM_Death_Left_01")));
            AppendValidAnim(Art.Falls, LoadDemo(
                TEXT("/Game/DEMO/Characters/Mannequins/Anims/Death/MM_Death_Right_01.MM_Death_Right_01")));
            AppendValidAnim(Art.Falls, LoadDemo(
                TEXT("/Game/DEMO/Characters/Mannequins/Anims/Death/MM_Death_Back_01.MM_Death_Back_01")));
        }
        else
        {
            const FString FighterAnimFolder = FString::Printf(
                TEXT("/Game/Characters/BackyardFighters/%s/%s"),
                FluidFighter,
                FCString::Strcmp(FluidFighter, TEXT("Frey")) == 0 ? TEXT("Animation") : TEXT("Combat"));
            Art.ComboStrike2 = LoadObject<UAnimSequenceBase>(nullptr,
                *FString::Printf(TEXT("%s/MM_Attack_02.MM_Attack_02"), *FighterAnimFolder));
            if (UAnimSequenceBase* Finisher = LoadFluid(TEXT("MM_Attack_03")))
            {
                Art.ComboFinisher = Finisher;
            }
            if (UAnimSequenceBase* Death = LoadFluid(TEXT("MM_Death_Front_01")))
            {
                Art.Fall = Death;
                Art.Falls.Add(Death);
            }
            AppendValidAnim(Art.Falls, LoadFluid(TEXT("MM_Death_Front_02")));
            AppendValidAnim(Art.Falls, LoadFluid(TEXT("MM_Death_Front_03")));
            AppendValidAnim(Art.Falls, LoadFluid(TEXT("MM_Death_Left_01")));
            AppendValidAnim(Art.Falls, LoadFluid(TEXT("MM_Death_Right_01")));
            AppendValidAnim(Art.Falls, LoadFluid(TEXT("MM_Death_Back_01")));
        }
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

    const TCHAR* StyleClip(const BackyardCatalog::FFightingStyle& Style, EBackyardAction Action,
        const FBackyardComboLink* Link)
    {
        if (Link && Link->bSignature) return Style.Signature;
        switch (Action)
        {
            case EBackyardAction::LightStrike: return Link ? Style.FollowLight : Style.Light;
            case EBackyardAction::HeavyStrike: return Link ? Style.FollowHeavy : Style.Heavy;
            case EBackyardAction::Kick: return Link ? Style.FollowKick : Style.Kick;
            default: return Style.Counter;
        }
    }

    // Normalized contact samples from the retargeted in-place sequences.
    float ContactPhase(const FString& Clip)
    {
        if (Clip == TEXT("SpiningHookKick")) return .575f;
        if (Clip == TEXT("AxeKick")) return .525f;
        if (Clip == TEXT("BackFist_R")) return .30f;
        if (Clip == TEXT("FrontKick_Havy")) return .40f;
        if (Clip.StartsWith(TEXT("SideKick")) || Clip == TEXT("FrontKick_R") ||
            Clip == TEXT("PunchHead_R_IP") || Clip == TEXT("OverHead_R_IP")) return .425f;
        if (Clip.Contains(TEXT("Kick"))) return Clip.EndsWith(TEXT("_L")) ? .35f : .45f;
        if (Clip == TEXT("BackFist_L") || Clip == TEXT("SuperMan_Punch_R") ||
            Clip == TEXT("UppercutHead_R_IP")) return .45f;
        return .40f;
    }

    void LoadFightPack(FBackyardFighterArt& Art, const TCHAR* Folder, const BackyardCatalog::FFightingStyle& Style)
    {
        if (!Art.Mesh) return;
        TMap<FString, UAnimSequenceBase*> Clips;
        const auto Fetch = [&](const FString& Name)
        {
            const FString Path = FString::Printf(TEXT("/Game/Characters/BackyardFighters/FightPack/%s/A_%s.A_%s"),
                Folder, *Name, *Name);
            auto* Clip = LoadObject<UAnimSequenceBase>(nullptr, *Path);
            if (!Clip || Clip->GetSkeleton() != Art.Mesh->GetSkeleton() || Clip->GetPlayLength() <= 0.f)
            {
                UE_LOG(LogTemp, Warning, TEXT("Using previous animations for %s. Invalid clip %s"), Folder, *Name);
                return false;
            }
            Clips.Add(Name, Clip);
            return true;
        };
        for (const TCHAR* Name : {TEXT("Idle_Active"), TEXT("Block_Idle"), TEXT("Crouch_Idle"),
            Style.Light, Style.Heavy, Style.Kick, Style.Counter, Style.FollowLight, Style.FollowKick,
            Style.FollowHeavy, Style.Signature, TEXT("HitLeg_L_IP"), TEXT("HitLeg_R_IP"),
            TEXT("Dodge_B"), TEXT("Dodge_F"), TEXT("Dodge_L"),
            TEXT("Dodge_R"), TEXT("BlockHit_F_IP"), TEXT("HitHead_L_IP"), TEXT("HitHead_R_IP"),
            TEXT("HitHead_F_IP"), TEXT("HitHead_Up_IP"), TEXT("HitBody_F_IP"), TEXT("FallBack"), TEXT("StandUp_Back")})
        {
            if (!Fetch(Name)) return;
        }
        TArray<TObjectPtr<UAnimSequenceBase>> Movement;
        for (const TCHAR* Gait : {TEXT("Move_"), TEXT("Run_")})
        {
            for (const TCHAR* Dir : {TEXT("F"), TEXT("F_R"), TEXT("R"), TEXT("B_R"), TEXT("B"), TEXT("B_L"), TEXT("L"), TEXT("F_L")})
            {
                const FString Key = FString(Gait) + Dir;
                if (!Fetch(Key)) return;
                Movement.Add(Clips[Key]);
            }
        }
        Art.FightMovement = MoveTemp(Movement);
        Art.FistPose = Art.LightStrike;
        Art.CombatIdle = Clips[TEXT("Idle_Active")];
        Art.Guard = Clips[TEXT("Block_Idle")];
        Art.CrouchIdle = Clips[TEXT("Crouch_Idle")];
        Art.LightStrike = Clips[Style.Light];
        Art.ComboStrike2 = Clips[Style.FollowLight];
        Art.Counter = Clips[Style.Counter];
        Art.HeavyStrike = Clips[Style.Heavy];
        Art.ComboFinisher = Clips[Style.FollowHeavy];
        Art.Kick = Clips[Style.Kick];
        Art.ComboKick = Clips[Style.FollowKick];
        Art.Signature = Clips[Style.Signature];
        Art.DodgeBack = Clips[TEXT("Dodge_B")];
        Art.DodgeForward = Clips[TEXT("Dodge_F")];
        Art.DodgeLeft = Clips[TEXT("Dodge_L")];
        Art.DodgeRight = Clips[TEXT("Dodge_R")];
        Art.BlockReaction = Clips[TEXT("BlockHit_F_IP")];
        Art.LightReactions = {Clips[TEXT("HitHead_F_IP")], Clips[TEXT("HitHead_L_IP")], Clips[TEXT("HitHead_R_IP")],
            Clips[TEXT("HitBody_F_IP")], Clips[TEXT("HitLeg_L_IP")], Clips[TEXT("HitLeg_R_IP")]};
        Art.HeavyReactions = {Clips[TEXT("HitHead_Up_IP")], Clips[TEXT("HitBody_F_IP")]};
        Art.Falls = {Clips[TEXT("FallBack")]};
        Art.GetUp = Clips[TEXT("StandUp_Back")];
        UE_LOG(LogTemp, Display, TEXT("FIGHT_PACK_BOUND %s %d clips"), Folder, Clips.Num());
    }

    class FBackyardRosterArtCache final : public FGCObject
    {
    public:
        static FBackyardRosterArtCache& Get()
        {
            static FBackyardRosterArtCache Cache;
            return Cache;
        }

        void EnsureLoaded()
        {
            if (bLoaded)
            {
                return;
            }
            bLoaded = true;

            FBackyardFighterArt& Survival = Roster[0];
            Survival.Mesh = LoadObject<USkeletalMesh>(nullptr,
                TEXT("/Game/Survival_Character/Meshes/SK_Survival_Character.SK_Survival_Character"));
            Survival.Locomotion = LoadObject<UBlendSpace>(nullptr,
                TEXT("/Game/Characters/BackyardFighters/Survival/Animation/BS_Idle_Walk_Run.BS_Idle_Walk_Run"));
            Survival.LightStrike = LoadObject<UAnimSequenceBase>(nullptr,
                TEXT("/Game/Characters/BackyardFighters/Survival/Animation/MM_Attack_01.MM_Attack_01"));
            Survival.HeavyStrike = LoadObject<UAnimSequenceBase>(nullptr,
                TEXT("/Game/Characters/BackyardFighters/Survival/Animation/MM_ChargedAttack.MM_ChargedAttack"));
            LoadReactionAnimations(Survival, TEXT("Survival"));
            LoadFluidCombatClips(Survival, TEXT("Survival"));

            FBackyardFighterArt& Bubba = Roster[1];
            Bubba.Mesh = LoadObject<USkeletalMesh>(nullptr,
                TEXT("/Game/Handyman/Meshes/Full_bodies/SK_Handyman_full_ver2.SK_Handyman_full_ver2"));
            Bubba.Locomotion = LoadObject<UBlendSpace>(nullptr,
                TEXT("/Game/Characters/BackyardFighters/Bubba/Animation/BS_Idle_Walk_Run.BS_Idle_Walk_Run"));
            Bubba.LightStrike = LoadObject<UAnimSequenceBase>(nullptr,
                TEXT("/Game/Characters/BackyardFighters/Bubba/Animation/MM_Attack_01.MM_Attack_01"));
            Bubba.HeavyStrike = LoadObject<UAnimSequenceBase>(nullptr,
                TEXT("/Game/Characters/BackyardFighters/Bubba/Animation/MM_ChargedAttack.MM_ChargedAttack"));
            LoadReactionAnimations(Bubba, TEXT("Bubba"));
            LoadFluidCombatClips(Bubba, TEXT("Bubba"));

            LoadRosterArt(Roster[2], TEXT("Ranger"), TEXT("/Game/Man/Mesh/Full/SK_Man_Full_03.SK_Man_Full_03"));
            LoadFluidCombatClips(Roster[2], TEXT("Ranger"));
            LoadRosterArt(Roster[3], TEXT("Scout"), TEXT("/Game/Adventures_woman/Mesh/Adventures_woman/Mesh_UE5/Full/SK_UE5_Adventures_woman_Full_01.SK_UE5_Adventures_woman_Full_01"));
            LoadFluidCombatClips(Roster[3], TEXT("Scout"));

            FBackyardFighterArt& EdoCitizen = Roster[4];
            EdoCitizen.Mesh = LoadObject<USkeletalMesh>(nullptr,
                TEXT("/Game/EDO_CITIZEN_X/RIGS/SK_EDO_CITIZEN_X.SK_EDO_CITIZEN_X"));
            EdoCitizen.Locomotion = LoadObject<UBlendSpace>(nullptr,
                TEXT("/Game/DEMO/Characters/Mannequins/Anims/Unarmed/BS_Idle_Walk_Run.BS_Idle_Walk_Run"));
            EdoCitizen.LightStrike = LoadObject<UAnimSequenceBase>(nullptr,
                TEXT("/Game/DEMO/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_01.MM_Attack_01"));
            EdoCitizen.HeavyStrike = LoadObject<UAnimSequenceBase>(nullptr,
                TEXT("/Game/DEMO/Characters/Mannequins/Anims/Unarmed/Attack/MM_ChargedAttack.MM_ChargedAttack"));
            EdoCitizen.Counter = LoadObject<UAnimSequenceBase>(nullptr,
                TEXT("/Game/DEMO/Characters/Mannequins/Anims/Unarmed/Attack/MM_Attack_02.MM_Attack_02"));
            LoadReactionAnimations(EdoCitizen, TEXT("EdoCitizen"));
            LoadFluidCombatClips(EdoCitizen, TEXT("EdoCitizen"), true);

            FBackyardFighterArt& Frey = Roster[5];
            Frey.Mesh = LoadObject<USkeletalMesh>(nullptr,
                TEXT("/Game/MetaHumans/FreyComplete/Body/SKM_MHC_Frey_Casual_BodyMesh.SKM_MHC_Frey_Casual_BodyMesh"));
            Frey.ModularVisualClass = LoadClass<AActor>(nullptr,
                TEXT("/Game/MetaHumans/FreyComplete/BP_FreyComplete.BP_FreyComplete_C"));
            Frey.Locomotion = LoadObject<UBlendSpace>(nullptr,
                TEXT("/Game/Characters/BackyardFighters/Frey/RosterLocomotion/BS_Idle_Walk_Run.BS_Idle_Walk_Run"));
            Frey.LightStrike = LoadObject<UAnimSequenceBase>(nullptr,
                TEXT("/Game/Characters/BackyardFighters/Frey/Animation/MM_Attack_01.MM_Attack_01"));
            Frey.HeavyStrike = LoadObject<UAnimSequenceBase>(nullptr,
                TEXT("/Game/Characters/BackyardFighters/Frey/Animation/MM_ChargedAttack.MM_ChargedAttack"));
            LoadReactionAnimations(Frey, TEXT("Frey"), TEXT("Animation"));
            LoadFluidCombatClips(Frey, TEXT("Frey"));

            FBackyardFighterArt& Daquan = Roster[6];
            Daquan.Mesh = LoadObject<USkeletalMesh>(nullptr,
                TEXT("/Game/MetaHumans/Daquan/Body/SKM_TestCharacter_BodyMesh.SKM_TestCharacter_BodyMesh"));
            Daquan.ModularVisualClass = LoadClass<AActor>(nullptr,
                TEXT("/Game/MetaHumans/Daquan/BP_Daquan.BP_Daquan_C"));
            Daquan.Locomotion = Frey.Locomotion;
            Daquan.LightStrike = Frey.LightStrike;
            Daquan.HeavyStrike = Frey.HeavyStrike;
            LoadReactionAnimations(Daquan, TEXT("Frey"), TEXT("Animation"));
            LoadFluidCombatClips(Daquan, TEXT("Frey"));
            const TCHAR* Folders[] = {TEXT("Survival"), TEXT("Bubba"), TEXT("Ranger"), TEXT("Scout"),
                TEXT("EdoCitizen"), TEXT("Frey"), TEXT("Daquan")};
            static_assert(UE_ARRAY_COUNT(Folders) == BackyardCatalog::FighterCount);
            for (int32 Index = 0; Index < BackyardCatalog::FighterCount; ++Index)
            {
                LoadFightPack(Roster[Index], Folders[Index], BackyardCatalog::Styles[Index]);
            }
        }

        const FBackyardFighterArt& GetArt(int32 Index)
        {
            EnsureLoaded();
            return Roster[FMath::Clamp(Index, 0, BackyardCatalog::FighterCount - 1)];
        }

        void AddReferencedObjects(FReferenceCollector& Collector) override
        {
            for (FBackyardFighterArt& Art : Roster)
            {
                Collector.AddReferencedObject(Art.Mesh);
                TObjectPtr<UClass> VisualClass(Art.ModularVisualClass.Get());
                Collector.AddReferencedObject(VisualClass);
                Collector.AddReferencedObject(Art.Locomotion);
                Collector.AddReferencedObject(Art.LightStrike);
                Collector.AddReferencedObject(Art.HeavyStrike);
                Collector.AddReferencedObject(Art.Kick);
                Collector.AddReferencedObject(Art.Counter);
                Collector.AddReferencedObject(Art.CombatIdle);
                Collector.AddReferencedObject(Art.ComboKick);
                Collector.AddReferencedObject(Art.FistPose);
                for (auto& Clip : Art.FightMovement) Collector.AddReferencedObject(Clip);
                Collector.AddReferencedObject(Art.ComboStrike2);
                Collector.AddReferencedObject(Art.ComboFinisher);
                Collector.AddReferencedObject(Art.Signature);
                Collector.AddReferencedObject(Art.Guard);
                Collector.AddReferencedObject(Art.DodgeBack);
                Collector.AddReferencedObject(Art.DodgeLeft);
                Collector.AddReferencedObject(Art.DodgeRight);
                Collector.AddReferencedObject(Art.DodgeForward);
                Collector.AddReferencedObject(Art.DashForward);
                Collector.AddReferencedObject(Art.CrouchIdle);
                for (TObjectPtr<UAnimationAsset>& Anim : Art.CrouchDirections)
                {
                    Collector.AddReferencedObject(Anim);
                }
                Collector.AddReferencedObject(Art.LightReaction);
                Collector.AddReferencedObject(Art.HeavyReaction);
                for (TObjectPtr<UAnimationAsset>& Anim : Art.LightReactions)
                {
                    Collector.AddReferencedObject(Anim);
                }
                for (TObjectPtr<UAnimationAsset>& Anim : Art.HeavyReactions)
                {
                    Collector.AddReferencedObject(Anim);
                }
                Collector.AddReferencedObject(Art.BlockReaction);
                Collector.AddReferencedObject(Art.Fall);
                for (TObjectPtr<UAnimationAsset>& Anim : Art.Falls)
                {
                    Collector.AddReferencedObject(Anim);
                }
                Collector.AddReferencedObject(Art.GetUp);
            }
        }

        FString GetReferencerName() const override
        {
            return TEXT("FBackyardRosterArtCache");
        }

    private:
        FBackyardFighterArt Roster[BackyardCatalog::FighterCount];
        bool bLoaded = false;
    };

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
        static constexpr FStrike Light{0.15, 0.42, 160, 12, 0};
        static constexpr FStrike Heavy{0.28, 0.68, 175, 24, 5};
        static constexpr FStrike Kick{0.20, 0.54, 188, 16, 3};
        static constexpr FStrike Counter{0.11, 0.38, 172, 18, 0};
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
    Movement->MaxAcceleration = 2600;
    Movement->BrakingDecelerationWalking = 1800;
    Movement->GroundFriction = 7.5f;
    Movement->BrakingFrictionFactor = 1.2f;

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
    PreloadedRosterAssets = {
        Survival.Object, Walk.Object, Light.Object, Heavy.Object,
        Bubba.Object, BubbaWalk.Object, BubbaLight.Object, BubbaHeavy.Object
    };
    static ConstructorHelpers::FObjectFinder<USoundWave> Impact(
        TEXT("/Game/Audio/Combat/SW_Impact.SW_Impact"));
    static ConstructorHelpers::FObjectFinder<USoundWave> GuardImpact(
        TEXT("/Game/Audio/Combat/SW_GuardImpact.SW_GuardImpact"));
    HitSound = Impact.Object;
    BlockSound = GuardImpact.Object;
    GetMesh()->SetSkeletalMeshAsset(Survival.Object);
    GetMesh()->SetRelativeLocationAndRotation(FVector(0, 0, -94), BaseMeshRotation);
    GetMesh()->SetAnimationMode(EAnimationMode::AnimationBlueprint);
    GetMesh()->SetAnimInstanceClass(UBackyardFighterAnimInstance::StaticClass());
}

void ABackyardFighter::BeginPlay()
{
    Super::BeginPlay();
    FBackyardRosterArtCache::Get().EnsureLoaded();
}

void ABackyardFighter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ABackyardFighter, Health);
    DOREPLIFETIME(ABackyardFighter, Slot);
    DOREPLIFETIME(ABackyardFighter, FighterIndex);
    DOREPLIFETIME(ABackyardFighter, CounterReadyUntil);
    DOREPLIFETIME(ABackyardFighter, bGuardHeld);
    DOREPLIFETIME(ABackyardFighter, bSprintHeld);
    DOREPLIFETIME(ABackyardFighter, bCrouchHeld);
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
    Input->BindAction("Sprint", IE_Pressed, this, &ABackyardFighter::SprintDown);
    Input->BindAction("Sprint", IE_Released, this, &ABackyardFighter::SprintUp);
    Input->BindAction("Crouch", IE_Pressed, this, &ABackyardFighter::CrouchDown);
    Input->BindAction("Crouch", IE_Released, this, &ABackyardFighter::CrouchUp);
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
    return !GetDefault<UBackyardComboSettings>()->Links.IsEmpty();
}

void ABackyardFighter::ResetForRound(const FTransform& SpawnTransform, int32 FighterSlot)
{
    Slot = FighterSlot;
    Health = MaxHealth;
    bGuardHeld = false;
    bSprintHeld = false;
    bCrouchHeld = false;
    bDoubleTapSprint = false;
    bExplicitSprintHeld = false;
    bWasMoveInputActive = false;
    LastTapTime = -10.0;
    LastTapDir = FVector2D::ZeroVector;
    NextReactionVariant = 0;
    bPendingStrike = false;
    QueuedStrike = EBackyardAction::Idle;
    QueuedCombo = NAME_None;
    ChainHits = 0;
    StrikeResult = EBackyardComboBreak::None;
    ComboFeedback = FBackyardComboFeedback{};
    bKnockedDownThisRound = false;
    StopDodgeMovement();
    StopCombatImpulse();
    NextDodgeAt = 0;
    CounterReadyUntil = 0;
    GuardStartedAt = -100;
    ActionState = FBackyardActionState{};
    PresentedAction = EBackyardAction::Idle;
    PresentedActionStart = -1;
    PresentedComboStep = NAME_None;
    if (UBackyardFighterAnimInstance* AnimInst = Cast<UBackyardFighterAnimInstance>(GetMesh()->GetAnimInstance()))
    {
        AnimInst->ResetRuntimeState();
    }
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
        const FVector RawInput = !GetPendingMovementInputVector().IsNearlyZero()
            ? GetPendingMovementInputVector() : GetLastMovementInputVector();
        const float ForwardInput = IsPlayerControlled()
            ? FVector::DotProduct(RawInput, GetActorForwardVector()) : 0.0f;
        const float LateralInput = IsPlayerControlled()
            ? FVector::DotProduct(RawInput, GetActorRightVector()) : 0.0f;
        EBackyardDodgeDirection Direction = EBackyardDodgeDirection::Back;
        if (ForwardInput > 0.45f)
        {
            Direction = EBackyardDodgeDirection::Forward;
        }
        else if (LateralInput > 0.45f)
        {
            Direction = EBackyardDodgeDirection::Right;
        }
        else if (LateralInput < -0.45f)
        {
            Direction = EBackyardDodgeDirection::Left;
        }
        ServerDodge(Direction);
    }
}

void ABackyardFighter::DodgeDirection(EBackyardDodgeDirection Direction)
{
    if (CanFight() && ActionState.Action == EBackyardAction::Idle)
    {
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

void ABackyardFighter::SprintDown()
{
    bExplicitSprintHeld = true;
    if (CanFight())
    {
        ServerSetSprint(true);
    }
}

void ABackyardFighter::SprintUp()
{
    bExplicitSprintHeld = false;
    if (!bDoubleTapSprint)
    {
        ServerSetSprint(false);
    }
}

void ABackyardFighter::CrouchDown()
{
    if (CanFight())
    {
        ServerSetCrouch(true);
    }
}

void ABackyardFighter::CrouchUp()
{
    ServerSetCrouch(false);
}

void ABackyardFighter::SetAction(EBackyardAction Action, double Now, double Duration,
    EBackyardDodgeDirection Direction, FName ComboStep, uint8 ReactionVariant)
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
    ActionState.ReactionVariant = ReactionVariant;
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

    if (HasAuthority())
    {
        FVector LungeDir = GetActorForwardVector().GetSafeNormal2D();
        float Distance = 180.0f;
        if (const ABackyardFighter* Opponent = GetOpponent())
        {
            const FVector Delta = Opponent->GetActorLocation() - GetActorLocation();
            Distance = Delta.Size2D();
            if (!Delta.IsNearlyZero())
            {
                LungeDir = Delta.GetSafeNormal2D();
            }
        }
        if (Distance > 88.0f && !LungeDir.IsNearlyZero())
        {
            float LungeSpeed = 210.0f;
            float LungeTime = 0.13f;
            switch (Action)
            {
                case EBackyardAction::HeavyStrike: LungeSpeed = 340.0f; LungeTime = 0.19f; break;
                case EBackyardAction::Kick: LungeSpeed = 290.0f; LungeTime = 0.16f; break;
                case EBackyardAction::CounterStrike: LungeSpeed = 300.0f; LungeTime = 0.15f; break;
                default: break;
            }
            ApplyCombatImpulse(LungeDir * LungeSpeed, LungeTime);
        }
    }
}

bool ABackyardFighter::TryQueueCombo(EBackyardAction Input, double Now)
{
    if (!HasComboRoutes())
    {
        return false;
    }
    const FBackyardComboLink* Link = GetDefault<UBackyardComboSettings>()->FindLink(GetComboNode(), Input, FighterIndex);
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
        case EBackyardDodgeDirection::Forward: TravelDirection = GetActorForwardVector(); break;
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
        NextDodgeAt = Now + 0.72;
        SetAction(EBackyardAction::Dodge, Now, DodgeDuration, Direction, NAME_None, NextReactionVariant++);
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

void ABackyardFighter::ApplyCombatImpulse(const FVector& Velocity, float Duration)
{
    StopCombatImpulse();
    if (!HasAuthority() || Velocity.IsNearlyZero() || Duration <= 0.0f)
    {
        return;
    }
    const TSharedPtr<FRootMotionSource_ConstantForce> Impulse = MakeShared<FRootMotionSource_ConstantForce>();
    Impulse->InstanceName = TEXT("BackyardCombatImpulse");
    Impulse->AccumulateMode = ERootMotionAccumulateMode::Override;
    Impulse->Priority = 90;
    Impulse->Force = Velocity;
    Impulse->Duration = Duration;
    Impulse->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::SetVelocity;
    Impulse->FinishVelocityParams.SetVelocity = FVector::ZeroVector;
    CombatMotionId = GetCharacterMovement()->ApplyRootMotionSource(Impulse);
}

void ABackyardFighter::StopCombatImpulse()
{
    if (CombatMotionId != 0)
    {
        GetCharacterMovement()->RemoveRootMotionSourceByID(CombatMotionId);
        CombatMotionId = 0;
    }
}

void ABackyardFighter::TriggerImpactFeel(bool bBlocked, bool bHeavy, bool bIsDefender)
{
    if (UBackyardFighterAnimInstance* AnimInst = Cast<UBackyardFighterAnimInstance>(GetMesh()->GetAnimInstance()))
    {
        const float HitStopDur = bBlocked ? 0.038f : (bHeavy ? 0.082f : 0.048f);
        AnimInst->TriggerHitStop(HitStopDur, bIsDefender);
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

void ABackyardFighter::ServerSetSprint_Implementation(bool bHeld)
{
    if (!bHeld || CanFight())
    {
        if (bSprintHeld != bHeld)
        {
            bSprintHeld = bHeld;
            ForceNetUpdate();
        }
    }
}

void ABackyardFighter::ServerSetCrouch_Implementation(bool bHeld)
{
    if (!bHeld || CanFight())
    {
        if (bCrouchHeld != bHeld)
        {
            bCrouchHeld = bHeld;
            ForceNetUpdate();
        }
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
            StopCombatImpulse();
            if (CanFight())
            {
                StrikeResult = ResolveStrike();
                const bool bComboStrike = !ActionState.ComboStep.IsNone() ||
                    (HasComboRoutes() && GetDefault<UBackyardComboSettings>()->GetRequiredHitStun(GetComboNode(), FighterIndex) > 0);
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
        if (IsPlayerControlled() && IsLocallyControlled())
        {
            const FVector RawInput = !GetPendingMovementInputVector().IsNearlyZero()
                ? GetPendingMovementInputVector() : GetLastMovementInputVector();
            const FVector2D Dir2D = FVector2D(RawInput.X, RawInput.Y).GetSafeNormal();
            const bool bInputActive = !Dir2D.IsNearlyZero();
            if (bInputActive && !bWasMoveInputActive)
            {
                if (Now - LastTapTime <= DoubleTapWindow && FVector2D::DotProduct(Dir2D, LastTapDir) > 0.65f)
                {
                    bDoubleTapSprint = true;
                    if (!bSprintHeld)
                    {
                        ServerSetSprint(true);
                    }
                }
                else
                {
                    LastTapTime = Now;
                    LastTapDir = Dir2D;
                }
            }
            else if (!bInputActive && bDoubleTapSprint)
            {
                bDoubleTapSprint = false;
                if (!bExplicitSprintHeld)
                {
                    ServerSetSprint(false);
                }
            }
            bWasMoveInputActive = bInputActive;
        }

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
            case EBackyardAction::Idle:
                MaxSpeed = IsGuarding() ? GuardSpeed
                    : (bCrouchHeld ? CrouchSpeed : (bSprintHeld ? RunSpeed : WalkSpeed));
                break;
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
    const double HitStun = HasComboRoutes() ? Settings->GetRequiredHitStun(GetComboNode(), FighterIndex) : 0.0;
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

    const EBackyardAction AttackerAction = Source.GetAction().Action;
    if (IsCrouching() &&
        (AttackerAction == EBackyardAction::LightStrike || AttackerAction == EBackyardAction::CounterStrike))
    {
        UE_LOG(LogTemp, Display, TEXT("Backyard Strike=%d Target=%d Outcome=crouch_dodged"), Source.Slot, Slot);
        return EBackyardComboBreak::Dodged;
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

    FVector PushDir = (GetActorLocation() - Source.GetActorLocation()).GetSafeNormal2D();
    if (PushDir.IsNearlyZero())
    {
        PushDir = -GetActorForwardVector().GetSafeNormal2D();
    }
    if (Health == 0 || (bHeavy && Health <= 52 && !bKnockedDownThisRound && !bBlocked))
    {
        ApplyCombatImpulse(PushDir * 410.0f, 0.24f);
    }
    else if (bBlocked)
    {
        ApplyCombatImpulse(PushDir * 150.0f, 0.11f);
    }
    else
    {
        ApplyCombatImpulse(PushDir * (bHeavy ? 360.0f : 210.0f), bHeavy ? 0.19f : 0.14f);
    }

    PlayContactCue(bBlocked, bHeavy);
    UE_LOG(LogTemp, Display, TEXT("Backyard Strike=%d Target=%d Outcome=%s Health=%d"),
        Source.Slot, Slot, bBlocked ? TEXT("blocked") : TEXT("hit"), Health);
    if (Health == 0)
    {
        bPendingStrike = false;
        SetAction(EBackyardAction::Knockout, Now, FallTime, EBackyardDodgeDirection::Back, NAME_None,
            NextReactionVariant++);
        if (ABackyardGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ABackyardGameMode>() : nullptr)
        {
            Mode->FinishRound(Source.Slot);
        }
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
            SetAction(EBackyardAction::Knockdown, Now, DownTime, EBackyardDodgeDirection::Back, NAME_None,
                NextReactionVariant++);
        }
        else
        {
            const FString Clip = StyleClip(BackyardCatalog::Styles[Source.FighterIndex], Source.ActionState.Action,
                GetDefault<UBackyardComboSettings>()->FindStep(Source.ActionState.ComboStep));
            const bool bBody = Clip.Contains(TEXT("Body")) || Clip.StartsWith(TEXT("MiddleKick")) ||
                Clip.StartsWith(TEXT("FrontKick")) || Clip.StartsWith(TEXT("SideKick"));
            const uint8 Reaction = bHeavy ? uint8(bBody) : Clip.StartsWith(TEXT("LowKick")) ?
                (Clip.EndsWith(TEXT("_L")) ? 5 : 4) : bBody ? 3 : NextReactionVariant++ % 3;
            SetAction(bHeavy ? EBackyardAction::HeavyHitStun : EBackyardAction::HitStun,
                Now, FMath::Max(bHeavy ? 0.38 : 0.24, RequiredHitStun),
                EBackyardDodgeDirection::Back, NAME_None, Reaction);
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
    TriggerImpactFeel(bBlocked, bHeavy, true);
    if (ABackyardFighter* Attacker = GetOpponent())
    {
        Attacker->TriggerImpactFeel(bBlocked, bHeavy, false);
    }
    if (UWorld* World = GetWorld())
    {
        if (APlayerController* PC = World->GetFirstPlayerController())
        {
            if (ABackyardCamera* Cam = Cast<ABackyardCamera>(PC->PlayerCameraManager))
            {
                Cam->TriggerImpactShake(bBlocked, bHeavy);
            }
        }
    }
}

const FBackyardFighterArt& ABackyardFighter::GetFighterArt(int32 Index) const
{
    return FBackyardRosterArtCache::Get().GetArt(Index);
}

void ABackyardFighter::UpdatePresentation(float DeltaSeconds)
{
    USkeletalMeshComponent* Body = GetMesh();
    const FBackyardFighterArt& Art = GetFighterArt(FighterIndex);
    bool bRefreshAnimAssets = false;
    if (FighterIndex != PresentedFighter)
    {
        FighterModularVisual::Remove(ModularVisual);
        Body->SetHiddenInGame(false, false);
        if (Body->GetSkeletalMeshAsset() != Art.Mesh)
        {
            Body->SetSkeletalMeshAsset(Art.Mesh);
        }
        if (Body->GetAnimationMode() != EAnimationMode::AnimationBlueprint ||
            Body->GetAnimClass() != UBackyardFighterAnimInstance::StaticClass())
        {
            Body->SetAnimationMode(EAnimationMode::AnimationBlueprint);
            Body->SetAnimInstanceClass(UBackyardFighterAnimInstance::StaticClass());
        }
        Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
        ModularVisual = FighterModularVisual::Attach(*Body, Art.ModularVisualClass);
        if (ModularVisual && ModularVisual->GetChildActor())
        {
            TInlineComponentArray<USkeletalMeshComponent*> Parts(ModularVisual->GetChildActor());
            for (USkeletalMeshComponent* Part : Parts)
            {
                if (Part->GetBoneIndex(TEXT("FACIAL_C_Jaw")) != INDEX_NONE)
                {
                    Part->AddTickPrerequisiteComponent(Body);
                    Part->SetAnimInstanceClass(UCombatFaceAnimInstance::StaticClass());
                    UE_LOG(LogTemp, Display, TEXT("Combat face bound to %s"), *Part->GetName());
                }
            }
        }
        PresentedFighter = FighterIndex;
        PresentedAction = EBackyardAction::Idle;
        PresentedActionStart = -1;
        PresentedComboStep = NAME_None;
        bRefreshAnimAssets = true;
        UE_LOG(LogTemp, Display, TEXT("Backyard fighter slot %d: %s"), Slot, *GetNameSafe(Art.Mesh));
    }

    UBackyardFighterAnimInstance* AnimInst = Cast<UBackyardFighterAnimInstance>(Body->GetAnimInstance());
    if (!AnimInst)
    {
        Body->SetAnimationMode(EAnimationMode::AnimationBlueprint);
        Body->SetAnimInstanceClass(UBackyardFighterAnimInstance::StaticClass());
        AnimInst = Cast<UBackyardFighterAnimInstance>(Body->GetAnimInstance());
        bRefreshAnimAssets = true;
    }
    if (!AnimInst)
    {
        return;
    }

    if (bRefreshAnimAssets)
    {
        AnimInst->ResetRuntimeState();
        UAnimSequenceBase* CombatIdleClip = Cast<UAnimSequenceBase>(Art.CombatIdle.Get());
        UAnimSequenceBase* GuardClip = Cast<UAnimSequenceBase>(Art.Guard.Get());
        AnimInst->SetBaseAssets(Art.Locomotion.Get(), CombatIdleClip ? CombatIdleClip : GuardClip, GuardClip);
        AnimInst->SetFightMovement(Art.FightMovement, Cast<UAnimSequenceBase>(Art.FistPose.Get()));

        TArray<UAnimSequenceBase*> CrouchDirs;
        CrouchDirs.SetNumZeroed(8);
        for (int32 i = 0; i < 8 && i < Art.CrouchDirections.Num(); ++i)
        {
            CrouchDirs[i] = Cast<UAnimSequenceBase>(Art.CrouchDirections[i].Get());
        }
        AnimInst->SetCrouchAssets(Cast<UAnimSequenceBase>(Art.CrouchIdle.Get()), CrouchDirs);
    }

    if (const ABackyardFighter* Other = GetOpponent())
    {
        AnimInst->SetOpponentOffset(GetActorRotation().UnrotateVector(Other->GetActorLocation() - GetActorLocation()));
    }
    const FVector LocalVel3D = GetActorRotation().UnrotateVector(GetVelocity());
    const float MaxMove = FMath::Max(GetCharacterMovement()->MaxWalkSpeed, 150.0f);
    AnimInst->SetMovementState(FVector2D(LocalVel3D.X, LocalVel3D.Y), MaxMove,
        IsGuarding(), IsCrouching(), IsSprinting());

    if (ActionState.Action == EBackyardAction::Idle)
    {
        if (PresentedAction != EBackyardAction::Idle)
        {
            AnimInst->ClearAction(0.18f);
            PresentedAction = EBackyardAction::Idle;
            PresentedComboStep = NAME_None;
        }
        return;
    }

    const bool bActionChanged = (PresentedAction != ActionState.Action) ||
        (!FMath::IsNearlyEqual(PresentedActionStart, ActionState.StartedAt, 1e-4)) ||
        (PresentedComboStep != ActionState.ComboStep);
    if (!bActionChanged)
    {
        return;
    }

    UAnimationAsset* ClipAsset = nullptr;
    FBackyardMotion Motion;
    Motion.Action = ActionState.Action;
    Motion.bPack = !Art.FightMovement.IsEmpty();
    Motion.Direction = ActionState.DodgeDirection;
    Motion.Side = ActionState.ReactionVariant % 2 ? -1.f : 1.f;
    float BlendIn = 0.08f;
    float BlendOut = 0.16f;
    switch (ActionState.Action)
    {
        case EBackyardAction::LightStrike:
            ClipAsset = ActionState.ComboStep.IsNone() ? Art.LightStrike : Art.ComboStrike2;
            Motion.bLeftHand = !ActionState.ComboStep.IsNone();
            Motion.Extension = Motion.bLeftHand ? .45f : .40f;
            BlendIn = 0.06f;
            BlendOut = 0.15f;
            break;
        case EBackyardAction::HeavyStrike:
            ClipAsset = Art.HeavyStrike;
            Motion.Extension = .65f;
            BlendIn = 0.08f;
            BlendOut = 0.18f;
            break;
        case EBackyardAction::Kick:
            ClipAsset = Art.Kick;
            Motion.Extension = .40f;
            BlendIn = 0.07f;
            BlendOut = 0.16f;
            break;
        case EBackyardAction::CounterStrike:
            ClipAsset = Art.ComboStrike2;
            Motion.Extension = .45f;
            BlendIn = 0.06f;
            BlendOut = 0.17f;
            break;
        case EBackyardAction::Dodge:
            switch (ActionState.DodgeDirection)
            {
                case EBackyardDodgeDirection::Forward:
                    ClipAsset = Art.DodgeForward;
                    break;
                case EBackyardDodgeDirection::Left: ClipAsset = Art.DodgeLeft; break;
                case EBackyardDodgeDirection::Right: ClipAsset = Art.DodgeRight; break;
                default: ClipAsset = Art.DodgeBack; break;
            }
            BlendIn = 0.08f;
            BlendOut = 0.16f;
            break;
        case EBackyardAction::HitStun:
            ClipAsset = PickVariantClip(Art.LightReactions, Art.LightReaction.Get(), ActionState.ReactionVariant);
            BlendIn = 0.05f;
            BlendOut = 0.15f;
            break;
        case EBackyardAction::HeavyHitStun:
            ClipAsset = PickVariantClip(Art.HeavyReactions, Art.HeavyReaction.Get(), ActionState.ReactionVariant);
            BlendIn = 0.06f;
            BlendOut = 0.18f;
            break;
        case EBackyardAction::BlockRecoil:
            ClipAsset = Art.BlockReaction;
            BlendIn = 0.05f;
            BlendOut = 0.14f;
            break;
        case EBackyardAction::Knockdown:
        case EBackyardAction::Knockout:
            ClipAsset = PickVariantClip(Art.Falls, Art.Fall.Get(), ActionState.ReactionVariant);
            BlendIn = 0.09f;
            BlendOut = 0.20f;
            break;
        case EBackyardAction::GetUp:
            ClipAsset = Art.GetUp;
            BlendIn = 0.18f;
            BlendOut = 0.18f;
            break;
        default:
            break;
    }

    if (Motion.bPack && Motion.Extension > 0.f)
    {
        const auto* Route = GetDefault<UBackyardComboSettings>()->FindStep(ActionState.ComboStep);
        const FString Clip = StyleClip(BackyardCatalog::Styles[FighterIndex], Motion.Action, Route);
        Motion.Extension = ContactPhase(Clip);
        Motion.bLeftHand = Clip.Contains(TEXT("_L")) || Clip.StartsWith(TEXT("SideKick")) ||
            Clip == TEXT("AxeKick") || Clip == TEXT("SpiningHookKick");
        if (Route && Route->bSignature) ClipAsset = Art.Signature;
        else if (Motion.Action == EBackyardAction::CounterStrike) ClipAsset = Art.Counter;
        else if (Motion.Action == EBackyardAction::HeavyStrike && Route) ClipAsset = Art.ComboFinisher;
        else if (Motion.Action == EBackyardAction::Kick && Route) ClipAsset = Art.ComboKick;
    }
    if (UAnimSequenceBase* Seq = Cast<UAnimSequenceBase>(ClipAsset))
    {
        const ABackyardGameState* Match = GetWorld()->GetGameState<ABackyardGameState>();
        const double Elapsed = Match ? FMath::Max(0.0, Match->GetServerWorldTimeSeconds() - ActionState.StartedAt) : 0.0;
        const bool bHoldFall = (ActionState.Action == EBackyardAction::Knockdown ||
            ActionState.Action == EBackyardAction::Knockout);
        const double Duration = bHoldFall
            ? FallTime : FMath::Max(0.05, ActionState.EndsAt - ActionState.StartedAt);
        if (Motion.Extension > 0.f)
        {
            const auto* Link = GetDefault<UBackyardComboSettings>()->FindStep(ActionState.ComboStep);
            Motion.Contact = float(GetStrike(ActionState.Action, Link).Startup);
            BlendIn = Motion.bPack && Link ? FMath::Min(.105f, Motion.Contact * .76f)
                : FMath::Min(BlendIn, Motion.Contact * .50f);
        }
        AnimInst->PlayAction(Seq, static_cast<float>(Duration), static_cast<float>(Elapsed),
            Motion, false, BlendIn, BlendOut, bHoldFall);
    }

    PresentedAction = ActionState.Action;
    PresentedActionStart = ActionState.StartedAt;
    PresentedComboStep = ActionState.ComboStep;
}
