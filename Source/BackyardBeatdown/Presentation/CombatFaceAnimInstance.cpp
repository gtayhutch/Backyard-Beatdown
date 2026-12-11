#include "CombatFaceAnimInstance.h"

#include "Animation/AnimInstanceProxy.h"
#include "AnimNodes/AnimNode_CopyPoseFromMesh.h"
#include "../BackyardFighter.h"
#include "Components/SkeletalMeshComponent.h"

namespace
{
    struct FCombatFaceProxy final : FAnimInstanceProxy
    {
        explicit FCombatFaceProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

        FAnimNode_CopyPoseFromMesh Copy;
        float Time = 0, Pain = 0, Effort = 0, Brace = 0, Closed = 0, Fatigue = 0;
        float BlinkOffset = 0;

        void PreUpdate(UAnimInstance* Instance, float Dt) override
        {
            FAnimInstanceProxy::PreUpdate(Instance, Dt);
            AActor* Visual = Instance->GetOwningActor();
            auto* Fighter = Visual ? Cast<ABackyardFighter>(Visual->GetParentActor()) : nullptr;
            if (!Fighter)
            {
                return;
            }
            Copy.SourceMeshComponent = Fighter->GetMesh();
            Copy.PreUpdate(Instance);
            Time += Dt;
            BlinkOffset = Fighter->GetSlot() == 0 ? 0.35f : 1.85f;
            const auto& State = Fighter->GetAction();
            using A = EBackyardAction;
            const A Action = State.Action;
            const bool bDown = Action == A::Knockout || Action == A::Knockdown;
            const bool bHurt = bDown || Action == A::HitStun || Action == A::HeavyHitStun;
            const bool bAttack = Action == A::HeavyStrike || Action == A::LightStrike ||
                Action == A::Kick || Action == A::CounterStrike;
            const auto Follow = [Dt](float& Weight, float Target, float Rate)
            {
                Weight += (Target - Weight) * (1.f - FMath::Exp(-Dt * (Target > Weight ? Rate : 8.f)));
            };
            Follow(Pain, bHurt ? (Action == A::HitStun ? .72f : 1.f) : 0.f, 48.f);
            Follow(Closed, bDown ? 1.f : 0.f, 20.f);
            Follow(Effort, bAttack ? (Action == A::LightStrike ? .62f : 1.f) : 0.f, 15.f);
            Follow(Brace, Fighter->IsGuarding() || Action == A::Dodge || Action == A::BlockRecoil ? 1.f : 0.f, 20.f);
            Fatigue = 1.f - Fighter->GetHealth() / float(ABackyardFighter::MaxHealth);
        }

        bool Evaluate(FPoseContext& Output) override
        {
            Copy.Evaluate_AnyThread(Output);
            const float T = FMath::Fmod(Time + BlinkOffset, 3.71f);
            const float Blink = FMath::SmoothStep(0.f, .055f, T) * (1.f - FMath::SmoothStep(.055f, .16f, T));
            const float Breath = .5f + .5f * FMath::Sin(Time * 3.8f + BlinkOffset);
            const float Strain = FMath::Max(Pain, Effort);
            const float Eyes = FMath::Max3(Blink * (1.f - Effort), Pain * .78f, Closed);
            Output.Curve.Set(TEXT("CTRL_expressions_eyeBlinkL"), Eyes);
            Output.Curve.Set(TEXT("CTRL_expressions_eyeBlinkR"), Eyes);
            const float Brow = .24f + Strain * .52f + Brace * .12f;
            Output.Curve.Set(TEXT("CTRL_expressions_browDownL"), Brow);
            Output.Curve.Set(TEXT("CTRL_expressions_browDownR"), Brow * .93f);
            const float Squint = .12f + Brace * .28f + Strain * .48f;
            Output.Curve.Set(TEXT("CTRL_expressions_eyeSquintInnerL"), Squint);
            Output.Curve.Set(TEXT("CTRL_expressions_eyeSquintInnerR"), Squint);
            Output.Curve.Set(TEXT("CTRL_expressions_noseWrinkleL"), Strain * .52f);
            Output.Curve.Set(TEXT("CTRL_expressions_noseWrinkleR"), Strain * .42f);
            Output.Curve.Set(TEXT("CTRL_expressions_mouthUpperLipRaiseL"), Strain * .44f);
            Output.Curve.Set(TEXT("CTRL_expressions_mouthUpperLipRaiseR"), Strain * .38f);
            Output.Curve.Set(TEXT("CTRL_expressions_jawOpen"), .025f + Breath * (.035f + Fatigue * .12f)
                + FMath::Max(Effort * .22f, Pain * .37f));
            return true;
        }
    };
}

FAnimInstanceProxy* UCombatFaceAnimInstance::CreateAnimInstanceProxy()
{
    return new FCombatFaceProxy(this);
}

void UCombatFaceAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy)
{
    delete Proxy;
}
