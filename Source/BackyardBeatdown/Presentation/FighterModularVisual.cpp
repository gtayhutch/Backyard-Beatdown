#include "FighterModularVisual.h"

#include "Components/ChildActorComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"

UChildActorComponent* FighterModularVisual::Attach(USkeletalMeshComponent& PoseMesh, TSubclassOf<AActor> VisualClass)
{
    if (!VisualClass || !PoseMesh.GetSkeletalMeshAsset())
    {
        return nullptr;
    }

    AActor* Owner = PoseMesh.GetOwner();
    if (!Owner)
    {
        return nullptr;
    }
    UChildActorComponent* Visual = NewObject<UChildActorComponent>(Owner);
    Owner->AddInstanceComponent(Visual);
    Visual->SetupAttachment(&PoseMesh);
    Visual->SetChildActorClass(VisualClass);
    Visual->RegisterComponent();

    if (AActor* VisualActor = Visual->GetChildActor())
    {
        VisualActor->SetActorEnableCollision(false);
        TInlineComponentArray<USkeletalMeshComponent*> Components(VisualActor);
        for (USkeletalMeshComponent* Component : Components)
        {
            if (Component->GetSkeletalMeshAsset() == PoseMesh.GetSkeletalMeshAsset())
            {
                Component->SetLeaderPoseComponent(&PoseMesh);
                PoseMesh.SetHiddenInGame(true, false);
                return Visual;
            }
        }
        UE_LOG(LogTemp, Warning, TEXT("Fighter modular visual %s has no body that matches the fighter pose mesh."),
            *GetNameSafe(VisualActor));
    }

    Remove(Visual);
    return nullptr;
}

void FighterModularVisual::Remove(UChildActorComponent* Visual)
{
    if (Visual)
    {
        if (AActor* Owner = Visual->GetOwner())
        {
            Owner->RemoveInstanceComponent(Visual);
        }
        Visual->DestroyComponent();
    }
}
