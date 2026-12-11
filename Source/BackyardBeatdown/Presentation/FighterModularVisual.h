#pragma once

#include "Templates/SubclassOf.h"

class AActor;
class UChildActorComponent;
class USkeletalMeshComponent;

namespace FighterModularVisual
{
    UChildActorComponent* Attach(USkeletalMeshComponent& PoseMesh, TSubclassOf<AActor> VisualClass);
    void Remove(UChildActorComponent* Visual);
}
