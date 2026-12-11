#include "FightingCharacterPawn.h"

#include "FightingAnimInstance.h"
#include "FighterModularVisual.h"
#include "FightingMatchManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "EngineUtils.h"

AFightingCharacterPawn::AFightingCharacterPawn()
{
    PrimaryActorTick.bCanEverTick = true;
    USceneComponent* Origin = CreateDefaultSubobject<USceneComponent>(TEXT("FighterOrigin"));
    SetRootComponent(Origin);
    MeshComp = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("FighterMesh"));
    MeshComp->SetupAttachment(Origin);
    MeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    MeshComp->SetGenerateOverlapEvents(false);
    MeshComp->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    MeshComp->SetAnimInstanceClass(UFightingAnimInstance::StaticClass());
    MeshComp->SetRelativeRotation(FRotator(0.0, -90.0, 0.0));
}

void AFightingCharacterPawn::BeginPlay()
{
    Super::BeginPlay();
    MeshRestLocation = MeshComp->GetRelativeLocation();
    BindModularVisual();
    if (!MatchManager.IsValid())
    {
        TActorIterator<AFightingMatchManager> Iterator(GetWorld());
        if (Iterator)
        {
            MatchManager = *Iterator;
        }
    }
    if (AFightingMatchManager* Match = MatchManager.Get())
    {
        AddTickPrerequisiteActor(Match);
        MeshComp->AddTickPrerequisiteActor(this);
        RefreshFromMatch();
    }
}

void AFightingCharacterPawn::BindModularVisual()
{
    FighterModularVisual::Attach(*MeshComp, ModularVisualClass);
}

void AFightingCharacterPawn::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    RefreshFromMatch();
}

void AFightingCharacterPawn::RefreshFromMatch()
{
    if (const AFightingMatchManager* Match = MatchManager.Get(); Match && FighterIndex >= 0 && FighterIndex < 2)
    {
        SyncFromSimulation(Match->GetPreviousSnapshot().Fighters[FighterIndex],
            Match->GetCurrentSnapshot().Fighters[FighterIndex], Match->GetRenderAlpha());
    }
}

void AFightingCharacterPawn::SyncFromSimulation(const FFighterSimState& PrevState, const FFighterSimState& CurrState, float RenderAlpha)
{
    const FVector Previous = PrevState.Position.ToFVector();
    const FVector Current = CurrState.Position.ToFVector();
    const AFightingMatchManager* Match = MatchManager.Get();
    const uint32 ResetSerial = Match ? Match->GetVisualResetSerial() : 0;
    const bool bSnap = !bHasVisualSample || ResetSerial != LastVisualResetSerial || FVector::DistSquared(Previous, Current) > FMath::Square(150.0);
    const float Alpha = bSnap ? 1.0f : FMath::Clamp(RenderAlpha, 0.0f, 1.0f);
    const double Yaw = PrevState.FacingYaw.ToFloat() + Alpha *
        FMath::FindDeltaAngleDegrees(PrevState.FacingYaw.ToFloat(), CurrState.FacingYaw.ToFloat());
    SetActorLocationAndRotation(FMath::Lerp(Previous, Current, Alpha), FRotator(0.0, Yaw, 0.0), false, nullptr, ETeleportType::TeleportPhysics);
    if (UFightingAnimInstance* Anim = GetFightingAnimInstance())
    {
        int32 ThrowID = CurrState.ActiveThrowID;
        if (Match && Match->GetCurrentSnapshot().ThrowLock.bActive && Match->GetCurrentSnapshot().ThrowLock.AttackerIndex == FighterIndex)
        {
            ThrowID = Match->GetCurrentSnapshot().ThrowLock.ThrowID;
        }
        Anim->UpdateFromSnapshot(CurrState, AnimSet, Match ? Match->GetMovesetAsset(FighterIndex) : nullptr, ThrowID, bSnap);
    }
    LastVisualResetSerial = ResetSerial;
    bHasVisualSample = true;
}

UFightingAnimInstance* AFightingCharacterPawn::GetFightingAnimInstance() const
{
    return Cast<UFightingAnimInstance>(MeshComp->GetAnimInstance());
}

void AFightingCharacterPawn::SetVisualHitOffset(const FVector& Offset)
{
    MeshComp->SetRelativeLocation(MeshRestLocation + Offset);
}
