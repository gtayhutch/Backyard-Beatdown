#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "CombatFaceAnimInstance.generated.h"

// The assembled face's RigLogic post-process consumes these controls after the neck pose is copied.
UCLASS(Transient)
class UCombatFaceAnimInstance final : public UAnimInstance
{
    GENERATED_BODY()
protected:
    FAnimInstanceProxy* CreateAnimInstanceProxy() override;
    void DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) override;
};
