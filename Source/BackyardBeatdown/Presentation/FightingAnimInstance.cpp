#include "FightingAnimInstance.h"

#include "../Data/MoveDataAsset.h"
#include "../Data/ThrowDataAsset.h"
#include "../SimCore/Types/SimTypes.h"
#include "Animation/AnimBlueprintGeneratedClass.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "AnimNodes/AnimNode_SequenceEvaluator.h"

namespace
{
    struct FFightingPoseNode final : FAnimNode_Base
    {
        void Initialize_AnyThread(const FAnimationInitializeContext& Context) override
        {
            Evaluator.SetTeleportToExplicitTime(true);
            Evaluator.Initialize_AnyThread(Context);
        }

        void CacheBones_AnyThread(const FAnimationCacheBonesContext& Context) override { Evaluator.CacheBones_AnyThread(Context); }

        void Update_AnyThread(const FAnimationUpdateContext& Context) override
        {
            Evaluator.Update_AnyThread(Context);
        }

        void SetPose(UAnimSequence* Sequence, float Time, int32 Frame, bool bSnap)
        {
            if (bSnap)
            {
                LastPose.Reset();
                BlendStartPose.Reset();
                TransitionFrames = BlendFrames;
            }
            else if (Evaluator.GetSequence() && Sequence && Evaluator.GetSequence() != Sequence)
            {
                BlendStartPose = LastPose;
                TransitionFrames = 0;
            }
            else if (Frame != LastFrame && TransitionFrames < BlendFrames)
            {
                TransitionFrames = FMath::Min(BlendFrames, TransitionFrames + FMath::Max(1, Frame - LastFrame));
            }
            LastFrame = Frame;
            Evaluator.SetSequence(Sequence);
            Evaluator.SetExplicitTime(Time);
        }

        void Evaluate_AnyThread(FPoseContext& Output) override
        {
            Evaluator.Evaluate_AnyThread(Output);
            const int32 Count = Output.Pose.GetNumBones();
            LastPose.SetNumUninitialized(Count);
            const float T = float(TransitionFrames) / BlendFrames;
            const float Alpha = T * T * (3.0f - 2.0f * T);
            for (int32 Bone = 0; Bone < Count; ++Bone)
            {
                FTransform& Pose = Output.Pose[FCompactPoseBoneIndex(Bone)];
                if (TransitionFrames < BlendFrames && BlendStartPose.Num() == Count)
                {
                    FTransform Blended;
                    Blended.Blend(BlendStartPose[Bone], Pose, Alpha);
                    Pose = Blended;
                }
                LastPose[Bone] = Pose;
            }
        }

    private:
        static constexpr int32 BlendFrames = 5;
        FAnimNode_SequenceEvaluator_Standalone Evaluator;
        TArray<FTransform> LastPose;
        TArray<FTransform> BlendStartPose;
        int32 TransitionFrames = BlendFrames;
        int32 LastFrame = 0;
    };

    struct FFightingPoseProxy final : FAnimInstanceProxy
    {
        explicit FFightingPoseProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}
        FAnimNode_Base* GetCustomRootNode() override { return &Pose; }

        void PreUpdate(UAnimInstance* Instance, float DeltaSeconds) override
        {
            FAnimInstanceProxy::PreUpdate(Instance, DeltaSeconds);
            auto& Anim = *static_cast<UFightingAnimInstance*>(Instance);
            Pose.SetPose(Anim.TargetSequence, Anim.ExplicitAnimTime, Anim.StateFrame, Anim.ConsumePoseSnap());
        }

    private:
        FFightingPoseNode Pose;
    };
}

UFightingAnimInstance::UFightingAnimInstance()
{
    SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
}

void UFightingAnimInstance::NativeInitializeAnimation()
{
    Super::NativeInitializeAnimation();
    SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
}

FAnimInstanceProxy* UFightingAnimInstance::CreateAnimInstanceProxy()
{
    return Cast<UAnimBlueprintGeneratedClass>(GetClass()) ? Super::CreateAnimInstanceProxy() : new FFightingPoseProxy(this);
}

void UFightingAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy)
{
    if (Cast<UAnimBlueprintGeneratedClass>(GetClass()))
    {
        Super::DestroyAnimInstanceProxy(Proxy);
    }
    else
    {
        delete static_cast<FFightingPoseProxy*>(Proxy);
    }
}

void UFightingAnimInstance::UpdateFromSnapshot(const FFighterSimState& Fighter, const UFighterAnimSetDataAsset* AnimSet,
    const UFighterMovesetDataAsset* Moveset, int32 ThrowID, bool bSnapPose)
{
    CurrentState = Fighter.CurrentState;
    StateFrame = Fighter.StateFrame;
    ActiveMoveID = Fighter.ActiveMoveID;
    GroundOrientation = Fighter.GroundOrientation;
    ActiveWakeupOption = Fighter.ActiveWakeupOption;
    bIsBackturned = Fighter.bIsBackturned;
    bSnapOnNextEvaluation |= bSnapPose;

    UAnimSequence* Sequence = nullptr;
    if (ThrowID >= 0)
    {
        Sequence = AnimSet ? AnimSet->ThrowAnimations.FindRef(ThrowID) : nullptr;
        if (!Sequence && Moveset && Moveset->Throws.IsValidIndex(ThrowID) && Moveset->Throws[ThrowID])
        {
            Sequence = Moveset->Throws[ThrowID]->AnimSequence;
        }
    }
    else if (ActiveMoveID >= 0)
    {
        Sequence = AnimSet ? AnimSet->MoveAnimations.FindRef(ActiveMoveID) : nullptr;
        if (!Sequence && Moveset && Moveset->Moves.IsValidIndex(ActiveMoveID) && Moveset->Moves[ActiveMoveID])
        {
            Sequence = Moveset->Moves[ActiveMoveID]->AnimSequence;
        }
    }
    if (!Sequence && AnimSet)
    {
        if (CurrentState == EFighterState::Grounded)
        {
            Sequence = AnimSet->GroundAnimations.FindRef(GroundOrientation);
        }
        if (!Sequence && ActiveWakeupOption != EWakeupOption::None)
        {
            Sequence = AnimSet->WakeupAnimations.FindRef(ActiveWakeupOption);
        }
        if (!Sequence)
        {
            Sequence = AnimSet->StateAnimations.FindRef(CurrentState);
        }
        if (!Sequence)
        {
            Sequence = AnimSet->StateAnimations.FindRef(EFighterState::Idle);
        }
    }
    TargetSequence = Sequence;
    const float Time = static_cast<float>(StateFrame) / kSimTickRate;
    const float Length = Sequence ? Sequence->GetPlayLength() : 0.0f;
    const bool bLoop = CurrentState == EFighterState::Idle || CurrentState == EFighterState::WalkForward ||
        CurrentState == EFighterState::WalkBackward || CurrentState == EFighterState::WhileRunning ||
        CurrentState == EFighterState::SidewalkLeft || CurrentState == EFighterState::SidewalkRight ||
        CurrentState == EFighterState::Stance;
    ExplicitAnimTime = Length > 0.0f ? (bLoop ? FMath::Fmod(Time, Length) : FMath::Min(Time, Length)) : 0.0f;
}

bool UFightingAnimInstance::ConsumePoseSnap()
{
    const bool bSnap = bSnapOnNextEvaluation;
    bSnapOnNextEvaluation = false;
    return bSnap;
}
