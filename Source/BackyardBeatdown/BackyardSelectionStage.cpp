#include "BackyardSelectionStage.h"

#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/BlendSpace.h"
#include "BackyardCatalog.h"
#include "BackyardFighter.h"
#include "Components/ChildActorComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Materials/MaterialInterface.h"
#include "Presentation/FighterModularVisual.h"
#include "Presentation/BackyardFighterAnimInstance.h"
#include "Animation/AnimSequence.h"

namespace
{
    FPostProcessSettings StageExposure(float Bias = -6.65f)
    {
        FPostProcessSettings Settings;
        Settings.bOverride_AutoExposureMethod = true;
        Settings.AutoExposureMethod = AEM_Manual;
        Settings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
        Settings.AutoExposureApplyPhysicalCameraExposure = false;
        Settings.bOverride_AutoExposureBias = true;
        Settings.AutoExposureBias = Bias;
        Settings.bOverride_MotionBlurAmount = true;
        Settings.MotionBlurAmount = 0;
        return Settings;
    }

    template <typename Component>
    Component* AddStageComponent(AActor* Stage, const FVector& Location)
    {
        Component* Part = NewObject<Component>(Stage);
        Part->SetupAttachment(Stage->GetRootComponent());
        Part->SetRelativeLocation(Location);
        Stage->AddInstanceComponent(Part);
        Part->RegisterComponent();
        return Part;
    }

    void SetPreviewArt(USkeletalMeshComponent* Model, int32 Index, bool bAnimate)
    {
        if (!Model)
        {
            return;
        }
        const FBackyardFighterArt& Art = GetDefault<ABackyardFighter>()->GetFighterArt(Index);
        if (Art.Mesh && Model->GetSkeletalMeshAsset() != Art.Mesh)
        {
            const TArray<USceneComponent*> Attachments = Model->GetAttachChildren();
            for (USceneComponent* Attachment : Attachments)
            {
                FighterModularVisual::Remove(Cast<UChildActorComponent>(Attachment));
            }
            Model->SetHiddenInGame(false, false);
            Model->SetSkeletalMeshAsset(Art.Mesh);
            // The unarmed blend space at zero speed gives the lineup a relaxed standing pose.
            UAnimationAsset* Pose = Art.Locomotion ? static_cast<UAnimationAsset*>(Art.Locomotion.Get())
                                                   : Art.CombatIdle.Get();
            UAnimSequence* BagIdle = bAnimate && FCString::Strcmp(BackyardCatalog::FighterFolders[Index], TEXT("Liberal")) == 0
                ? LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Characters/BackyardFighters/Liberal/Animation/MM_Idle.MM_Idle"))
                : nullptr;
            if (BagIdle)
            {
                Model->SetAnimInstanceClass(UBackyardFighterAnimInstance::StaticClass());
                if (auto* Preview = Cast<UBackyardFighterAnimInstance>(Model->GetAnimInstance()))
                {
                    Preview->SetBagPreview(BagIdle);
                }
                else Model->PlayAnimation(Pose, true);
            }
            else Model->PlayAnimation(Pose, true);
            Model->ClearMorphTargets();
            if (Art.bCombatFace)
            {
                Model->SetMorphTarget(TEXT("Smirk"), .86f);
                Model->SetMorphTarget(TEXT("Scowl"), .25f);
            }
            if (UAnimSingleNodeInstance* Animation = Model->GetSingleNodeInstance())
            {
                Animation->SetPosition(bAnimate ? 0.04f + 0.37f * Index : 0.35f, false);
                Animation->SetBlendSpacePosition(FVector::ZeroVector);
                Animation->SetPlaying(bAnimate);
            }
            if (UChildActorComponent* Visual = FighterModularVisual::Attach(*Model, Art.ModularVisualClass))
            {
                TInlineComponentArray<UPrimitiveComponent*> Parts(Visual->GetChildActor());
                for (UPrimitiveComponent* Part : Parts)
                {
                    Part->SetLightingChannels(false, true, false);
                }
            }
        }
    }
}

ABackyardSelectionStage::ABackyardSelectionStage()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("StageRoot")));
    PrimaryActorTick.bCanEverTick = true;
    bReplicates = false;
}

void ABackyardSelectionStage::BuildStage(bool bShowPartner)
{
    bTwoFighters = bShowPartner;
    const FVector StageOffset(0, 8500, 1600);
    SetActorLocation(StageOffset);

    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    UMaterialInterface* Wall = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Scene_Warehouse/Assets/MS/Surfaces/Ind_War_Wall_Facade_Concrete_New_01/MI_Ind_War_Wall_Facade_Concrete_New_01_A.MI_Ind_War_Wall_Facade_Concrete_New_01_A"));
    UMaterialInterface* Floor = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Scene_Warehouse/Assets/MS/Surfaces/Ind_War_Floor_Concrete_Smooth_01/MI_Ind_War_Floor_Concrete_Smooth_01_A.MI_Ind_War_Floor_Concrete_Smooth_01_A"));
    UMaterialInterface* Shutter = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Scene_Warehouse/Assets/MS/Surfaces/Ind_War_Garage_Door_Metal_Worn_01/MI_Ind_War_Garage_Door_Metal_Worn_01.MI_Ind_War_Garage_Door_Metal_Worn_01"));
    const auto Place = [this, Cube](const FVector& Origin, const FVector& Size, UMaterialInterface* Paint)
    {
        UStaticMeshComponent* Panel = AddStageComponent<UStaticMeshComponent>(this, Origin);
        Panel->SetStaticMesh(Cube);
        Panel->SetRelativeScale3D(Size / 100.0);
        Panel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Panel->SetLightingChannels(false, true, false);
        if (Paint)
        {
            Panel->SetMaterial(0, Paint);
        }
        return Panel;
    };
    Place(FVector(0, 20, -11), FVector(1000, 1100, 22), Floor);
    Place(FVector(0, -312, 235), FVector(1000, 45, 470), Wall);
    Place(FVector(0, -270, 29), FVector(1000, 32, 58), Floor);
    Place(FVector(0, -216, 312), FVector(1000, 90, 15), Floor);
    for (float X : {-400.0f, -212.0f, 62.0f, 395.0f})
    {
        Place(FVector(X, -278, 172), FVector(9, 26, 344), Floor);
    }
    Place(FVector(6, -247, 154), FVector(268, 11, 308), Shutter);
    Place(FVector(6, -236, 311), FVector(306, 23, 18), Wall);
    for (float X : {-138.0f, 150.0f})
    {
        Place(FVector(X, -236, 154), FVector(15, 23, 308), Wall);
    }

    const auto MakeModel = [this](const FVector& Location, float Yaw)
    {
        USkeletalMeshComponent* Model = AddStageComponent<USkeletalMeshComponent>(this, Location);
        Model->SetRelativeRotation(FRotator(0, Yaw, 0));
        Model->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Model->SetLightingChannels(false, true, false);
        Model->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
        return Model;
    };
    const auto Light = [this](const FVector& Location, float Lumens, float Radius, const FLinearColor& Color)
    {
        UPointLightComponent* Lamp = AddStageComponent<UPointLightComponent>(this, Location);
        Lamp->SetIntensityUnits(ELightUnits::Lumens);
        Lamp->SetIntensity(Lumens);
        Lamp->SetAttenuationRadius(Radius);
        Lamp->SetLightColor(Color);
        Lamp->SetLightingChannels(false, true, false);
        Lamp->SetSourceRadius(50);
        return Lamp;
    };
    Light(FVector(-190, 255, 285), 52000, 780, FLinearColor(1.0, 0.81, 0.61));
    Light(FVector(270, 215, 275), 41000, 760, FLinearColor(0.81, 0.94, 1.0));
    Light(FVector(-256, -182, 255), 23000, 470, FLinearColor(1.0, 0.42, 0.18));
    Light(FVector(280, -181, 252), 28500, 465, FLinearColor(0.36, 0.73, 0.77));
    PlayerPreview = MakeModel(bTwoFighters ? FVector(-112, 28, 0) : FVector(0, 28, 0), -23);
    if (bTwoFighters)
    {
        PartnerPreview = MakeModel(FVector(141, -24, 0), 22);
    }

    Portraits.SetNum(BackyardCatalog::FighterCount);
    for (int32 Index = 0; Index < BackyardCatalog::FighterCount; ++Index)
    {
        const FVector Booth(1500 + Index * 390, -500, 0);
        USkeletalMeshComponent* Model = MakeModel(Booth, Index % 2 == 0 ? -17 : 17);
        SetPreviewArt(Model, Index, false);
        Place(Booth + FVector(0, -65, 151), FVector(210, 12, 265), Wall);
        UPointLightComponent* Key = Light(Booth + FVector(-50, 120, 211), 15300, 310,
            FLinearColor(1.0, 0.86, 0.71));
        Key->SetCastShadows(false);
        UPointLightComponent* Fill = Light(Booth + FVector(66, 64, 163), 7100, 290,
            FLinearColor(0.64, 0.85, 0.9));
        Fill->SetCastShadows(false);
        USceneCaptureComponent2D* Camera = AddStageComponent<USceneCaptureComponent2D>(this, Booth);
        Camera->bCaptureEveryFrame = false;
        Camera->bCaptureOnMovement = false;
        Camera->bAlwaysPersistRenderingState = true;
        Camera->SetRelativeLocation(Booth + FVector(0, 195, 165));
        Camera->SetRelativeRotation(FRotator(-2, -90, 0));
        Camera->FOVAngle = 27;
        Camera->PostProcessSettings = StageExposure(-7.65f);
        Camera->CaptureSource = SCS_FinalColorLDR;
        Camera->ShowFlags.SetMotionBlur(false);
        Camera->ShowFlags.SetGrain(false);
        Camera->ShowFlags.SetAmbientOcclusion(false);
        Camera->ShowFlags.SetLumenGlobalIllumination(false);
        Camera->ShowFlags.SetLumenReflections(false);
        Camera->ShowFlags.SetScreenSpaceReflections(false);
        UTextureRenderTarget2D* Target = NewObject<UTextureRenderTarget2D>(Camera);
        Target->RenderTargetFormat = RTF_RGBA8;
        Target->ClearColor = FLinearColor(0.022f, 0.025f, 0.025f, 1.0f);
        Target->InitAutoFormat(360, 184);
        Camera->TextureTarget = Target;
        PortraitCameras.Add(Camera);
        Portraits[Index].DrawAs = ESlateBrushDrawType::Image;
        Portraits[Index].SetResourceObject(Target);
        Portraits[Index].SetImageSize(FVector2f(180, 92));
    }
}

void ABackyardSelectionStage::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    PortraitWarmup += DeltaSeconds;
    if (PortraitWarmup < 0.17f + PortraitPasses * 0.12f)
    {
        return;
    }
    for (USceneCaptureComponent2D* Camera : PortraitCameras)
    {
        Camera->CaptureSceneDeferred();
    }
    if (++PortraitPasses >= 3)
    {
        SetActorTickEnabled(false);
    }
}

void ABackyardSelectionStage::SetFighters(int32 Fighter, int32 Partner)
{
    SetPreviewArt(PlayerPreview, Fighter, true);
    SetPreviewArt(PartnerPreview, Partner, true);
}

void ABackyardSelectionStage::GetView(FMinimalViewInfo& View) const
{
    const FVector Location = FVector(0, 654, 117);
    const FVector Focus = FVector(0, 0, 62);
    View.Location = GetActorLocation() + Location;
    View.Rotation = (Focus - Location).Rotation();
    View.FOV = 49;
    View.AspectRatio = 16.0f / 9.0f;
    View.bConstrainAspectRatio = true;
    View.PostProcessBlendWeight = 1.0f;
    View.PostProcessSettings = StageExposure();
}

const FSlateBrush* ABackyardSelectionStage::GetPortrait(int32 Fighter) const
{
    return Portraits.IsValidIndex(Fighter) ? &Portraits[Fighter] : nullptr;
}
