#include "BackyardFighterAnimInstance.h"

#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSequenceBase.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/BlendSpace.h"
#include "AnimationRuntime.h"
#include "BoneContainer.h"
#include "../BackyardFighter.h"
#include "TwoBoneIK.h"
#include "ReferenceSkeleton.h"

namespace
{
    float SmoothCubic01(float X)
    {
        const float T = FMath::Clamp(X, 0.0f, 1.0f);
        return T * T * (3.0f - 2.0f * T);
    }

    void EvaluateClipPose(const UAnimSequenceBase* Clip, float SampleTime, bool bLooping, FPoseContext& OutPose)
    {
        if (!Clip || Clip->GetSkeleton() != OutPose.Pose.GetBoneContainer().GetSkeletonAsset())
        {
            OutPose.ResetToRefPose();
            return;
        }
        const float Length = FMath::Max(Clip->GetPlayLength(), 0.001f);
        const float ClampedTime = bLooping ? FMath::Fmod(FMath::Max(SampleTime, 0.0f), Length)
            : FMath::Clamp(SampleTime, 0.0f, Length);
        FAnimationPoseData PoseData(OutPose);
        const FAnimExtractContext Extract(static_cast<double>(ClampedTime), false);
        Clip->GetAnimationPose(PoseData, Extract);
        // Character travel is already applied by the match. The source heavy
        // advances another 159 cm if we also apply its horizontal root track.
        if (OutPose.Pose.GetNumBones() > 0)
        {
            FTransform& Root = OutPose.Pose[FCompactPoseBoneIndex(0)];
            Root.SetTranslation(FVector(0, 0, Root.GetTranslation().Z));
        }
    }

    void BlendPoses(FPoseContext& InOutA, FPoseContext& PoseB, float AlphaB)
    {
        if (AlphaB <= 0.005f)
        {
            return;
        }
        if (AlphaB >= 0.995f)
        {
            InOutA.Pose.CopyBonesFrom(PoseB.Pose);
            InOutA.Curve.CopyFrom(PoseB.Curve);
            return;
        }
        FPoseContext Blended(InOutA);
        const FAnimationPoseData DataA(InOutA);
        const FAnimationPoseData DataB(PoseB);
        FAnimationPoseData BlendedData(Blended);
        FAnimationRuntime::BlendTwoPosesTogether(DataA, DataB, 1.0f - AlphaB, BlendedData);
        InOutA.Pose.CopyBonesFrom(Blended.Pose);
        InOutA.Curve.CopyFrom(Blended.Curve);
    }

    void BlendPosesPerBone(FPoseContext& InOutA, FPoseContext& PoseB, const TArray<float>& WeightsB)
    {
        FPoseContext Blended(InOutA);
        const FAnimationPoseData DataA(InOutA);
        const FAnimationPoseData DataB(PoseB);
        FAnimationPoseData BlendedData(Blended);
        FAnimationRuntime::BlendTwoPosesTogetherPerBone(DataA, DataB, WeightsB, BlendedData);
        InOutA.Pose.CopyBonesFrom(Blended.Pose);
        InOutA.Curve.CopyFrom(Blended.Curve);
    }

    bool EvaluateDirectionalRing(const UAnimSequenceBase* const Ring[8], float DirectionDeg, float Phase,
        const USkeleton* ReqSkel, FPoseContext& OutPose)
    {
        const float NormDeg = FMath::Fmod(FMath::Fmod(DirectionDeg, 360.0f) + 360.0f, 360.0f);
        const float SectorF = NormDeg / 45.0f;
        const int32 Idx0 = FMath::FloorToInt(SectorF) % 8;
        const int32 Idx1 = (Idx0 + 1) % 8;
        const float Frac = SmoothCubic01(SectorF - FMath::FloorToFloat(SectorF));

        const UAnimSequenceBase* Clip0 = Ring[Idx0];
        const UAnimSequenceBase* Clip1 = Ring[Idx1];
        if (!Clip0 || Clip0->GetSkeleton() != ReqSkel)
        {
            Clip0 = Clip1;
        }
        if (!Clip0 || Clip0->GetSkeleton() != ReqSkel)
        {
            return false;
        }

        EvaluateClipPose(Clip0, Phase * Clip0->GetPlayLength(), true, OutPose);
        if (Clip1 && Clip1 != Clip0 && Clip1->GetSkeleton() == ReqSkel && Frac > 0.01f)
        {
            FPoseContext Pose1(OutPose);
            EvaluateClipPose(Clip1, Phase * Clip1->GetPlayLength(), true, Pose1);
            BlendPoses(OutPose, Pose1, Frac);
        }
        return true;
    }

    void ApplyLocalBoneRotation(FPoseContext& Pose, FCompactPoseBoneIndex BoneIdx, const FRotator& DeltaRot)
    {
        if (BoneIdx.IsValid() && Pose.Pose.IsValidIndex(BoneIdx))
        {
            FTransform BoneT = Pose.Pose[BoneIdx];
            BoneT.SetRotation((BoneT.GetRotation() * DeltaRot.Quaternion()).GetNormalized());
            Pose.Pose[BoneIdx] = BoneT;
        }
    }
}

struct FActionSlotState
{
    UAnimSequenceBase* Clip = nullptr;
    float Elapsed = 0.0f;
    float Duration = 0.45f;
    FBackyardMotion Motion;
    bool bLooping = false;
    bool bHoldAtEnd = false;

    bool IsValidFor(const USkeleton* RequiredSkeleton) const
    {
        return Clip && Clip->GetSkeleton() == RequiredSkeleton;
    }

    float GetSampleTime() const
    {
        if (!Clip)
        {
            return 0.0f;
        }
        if (bLooping)
        {
            return Elapsed;
        }
        const float Progress = Duration > KINDA_SMALL_NUMBER ? FMath::Clamp(Elapsed / Duration, 0.0f, 1.0f) : 1.0f;
        // Measured extension keys in the roster clips. Preserve the server contact
        // frame even when a combo shortens the startup of the same animation.
        if (Motion.Contact > 0.f)
        {
            const float Start = Motion.Extension > .6f ? .27f : .045f;
            const float Windup = FMath::Clamp(Elapsed / Motion.Contact, 0.f, 1.f);
            const float Return = FMath::Clamp((Elapsed - Motion.Contact) /
                FMath::Max(.01f, Duration - Motion.Contact), 0.f, 1.f);
            const float Sample = FMath::Lerp(Start, Motion.Extension, Windup * (.65f + .35f * Windup))
                + (.94f - Motion.Extension) * Return * (1.45f - .45f * Return);
            return Sample * Clip->GetPlayLength();
        }
        if (!Motion.bPack && Motion.Action == EBackyardAction::Dodge && Motion.Direction == EBackyardDodgeDirection::Forward)
        {
            return (1.f - Progress) * Clip->GetPlayLength();
        }
        return Progress * Clip->GetPlayLength();
    }
};

struct FBackyardFighterAnimInstanceProxy : public FAnimInstanceProxy
{
    explicit FBackyardFighterAnimInstanceProxy(UAnimInstance* InAnimInstance)
        : FAnimInstanceProxy(InAnimInstance)
    {
    }

    void ExtractLocomotionRings(const UBlendSpace* BS)
    {
        for (int32 i = 0; i < 8; ++i)
        {
            WalkRing[i] = nullptr;
            RunRing[i] = nullptr;
        }
        WalkRingCount = 0;
        RunRingCount = 0;
        CachedLocomotion = BS;
        if (!BS)
        {
            return;
        }

        const FBlendParameter& FirstParam = BS->GetBlendParameter(0);
        const bool bDirectionFirst = FirstParam.DisplayName.Contains(TEXT("Direction"));
        for (const FBlendSample& Sample : BS->GetBlendSamples())
        {
            UAnimSequenceBase* Seq = Sample.Animation.Get();
            if (!Seq)
            {
                continue;
            }
            const float Dir = bDirectionFirst ? Sample.SampleValue.X : Sample.SampleValue.Y;
            const float Spd = bDirectionFirst ? Sample.SampleValue.Y : Sample.SampleValue.X;
            const int32 Sector = ((FMath::RoundToInt(Dir / 45.0f) % 8) + 8) % 8;
            if (Spd >= 200.0f && Spd <= 420.0f)
            {
                if (!WalkRing[Sector])
                {
                    ++WalkRingCount;
                }
                WalkRing[Sector] = Seq;
            }
            else if (Spd >= 450.0f)
            {
                if (!RunRing[Sector])
                {
                    ++RunRingCount;
                }
                RunRing[Sector] = Seq;
            }
        }
    }

    float GetGuardAlpha() const { return GuardAlpha; }

    void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override
    {
        FAnimInstanceProxy::PreUpdate(InAnimInstance, DeltaSeconds);

        UBackyardFighterAnimInstance* Owner = Cast<UBackyardFighterAnimInstance>(InAnimInstance);
        if (!Owner)
        {
            return;
        }

        if (Owner->bHasPendingReset)
        {
            Owner->bHasPendingReset = false;
            Active = FActionSlotState{};
            Outgoing = FActionSlotState{};
            ActionAlpha = 0.0f;
            ActionFadeOutTimer = 0.0f;
            ActionFadeOutDuration = 0.0f;
            CrossFadeTimer = 0.0f;
            CrossFadeDuration = 0.0f;
            GuardAlpha = 0.0f;
            MoveAlpha = 0.0f;
            RunAlpha = 0.0f;
            CrouchAlpha = 0.0f;
            const auto* Fighter = Cast<ABackyardFighter>(Owner->GetOwningActor());
            IdleTime = Fighter && Fighter->GetSlot() == 1 ? .73f : 0.f;
            WalkPhase = 0.0f;
            RunPhase = 0.0f;
            CrouchPhase = 0.0f;
            SmoothedDirectionDeg = 0.0f;
            SmoothedVelocity = FVector2D::ZeroVector;
            VelocityAccel = FVector2D::ZeroVector;
            HitStopRemaining = 0.0f;
            HitStopDuration = 0.0f;
            bHitStopShake = false;
        }

        Locomotion = Owner->LocomotionBlendSpace.Get();
        if (Owner->FightMovement.Num() == 16)
        {
            bPack = true;
            WalkRingCount = RunRingCount = 8;
            for (int32 I = 0; I < 8; ++I)
            {
                WalkRing[I] = Owner->FightMovement[I].Get();
                RunRing[I] = Owner->FightMovement[I + 8].Get();
            }
        }
        else if (bPack || Locomotion != CachedLocomotion)
        {
            bPack = false;
            ExtractLocomotionRings(Locomotion);
        }
        CombatIdle = Owner->CombatIdleClip.Get();
        bBagPreview = Owner->bBagPreview;
        Fists = Owner->FistPose.Get();
        GuardClip = Owner->GuardClip.Get();
        CrouchIdle = Owner->CrouchIdleClip.Get();
        CrouchRingCount = 0;
        for (int32 i = 0; i < 8; ++i)
        {
            CrouchRing[i] = i < Owner->CrouchDirectionClips.Num() ? Owner->CrouchDirectionClips[i].Get() : nullptr;
            if (CrouchRing[i])
            {
                ++CrouchRingCount;
            }
        }

        if (HitStopRemaining <= 0.f)
        {
            Lateral = Owner->TargetLateral;
            Distance = FMath::Clamp(Owner->TargetDistance, 65.f, 180.f);
            StanceOffset = FMath::FInterpTo(StanceOffset, FMath::Clamp((118.f - Distance) * .5f, 0.f, 24.f),
                DeltaSeconds, 32.f);
        }
        TargetLocalVelocity = Owner->TargetLocalVelocity;
        TargetMaxSpeed = FMath::Max(Owner->TargetMaxSpeed, 60.0f);
        bGuarding = Owner->bTargetGuarding;
        bCrouching = Owner->bTargetCrouching;
        bSprinting = Owner->bTargetSprinting;

        if (Owner->bHasPendingHitStop)
        {
            Owner->bHasPendingHitStop = false;
            HitStopDuration = FMath::Max(Owner->PendingHitStopDuration, 0.0f);
            HitStopRemaining = HitStopDuration;
            if (!Owner->bPendingHitStopShake && Active.Motion.Contact > 0.f &&
                Active.Elapsed <= Active.Motion.Contact + .055f)
            {
                Active.Elapsed = Active.Motion.Contact;
            }
            bHitStopShake = Owner->bPendingHitStopShake;
        }

        if (Owner->bHasPendingAction)
        {
            Owner->bHasPendingAction = false;
            Owner->bHasPendingClear = false;
            if (Active.Clip && ActionAlpha > 0.02f)
            {
                Outgoing = Active;
                OutgoingBaseAlpha = ActionAlpha;
            }
            else
            {
                Outgoing = FActionSlotState{};
                OutgoingBaseAlpha = ActionAlpha;
            }
            CrossFadeDuration = FMath::Max(Owner->PendingBlendIn, 0.02f);
            CrossFadeTimer = CrossFadeDuration;

            Active.Clip = Owner->QueuedActionClip.Get();
            Active.Duration = FMath::Max(Owner->PendingDuration, 0.05f);
            Active.Elapsed = FMath::Max(Owner->PendingElapsed, 0.0f);
            Active.Motion = Owner->PendingMotion;
            Active.bLooping = Owner->bPendingLooping;
            Active.bHoldAtEnd = Owner->bPendingHoldAtEnd;
            ActionBlendOut = FMath::Max(Owner->PendingBlendOut, 0.05f);
            ActionFadeOutDuration = 0.0f;
            ActionFadeOutTimer = 0.0f;
        }
        else if (Owner->bHasPendingClear)
        {
            Owner->bHasPendingClear = false;
            if (Active.Clip && ActionFadeOutDuration <= 0.0f)
            {
                ActionFadeOutDuration = FMath::Max(Owner->PendingClearBlendOut, 0.04f);
                ActionFadeOutTimer = ActionFadeOutDuration * FMath::Clamp(ActionAlpha, 0.05f, 1.0f);
            }
        }
    }

    void Update(float DeltaSeconds) override
    {
        float EffectiveDelta = DeltaSeconds;
        if (HitStopRemaining > 0.0f)
        {
            EffectiveDelta = FMath::Max(0.f, DeltaSeconds - HitStopRemaining);
            HitStopRemaining = FMath::Max(0.0f, HitStopRemaining - DeltaSeconds);
        }

        const FVector2D PrevSmoothed = SmoothedVelocity;
        SmoothedVelocity = FMath::Vector2DInterpTo(SmoothedVelocity, TargetLocalVelocity, DeltaSeconds, 23.0f);
        const FVector2D InstAccel = DeltaSeconds > KINDA_SMALL_NUMBER
            ? (SmoothedVelocity - PrevSmoothed) / DeltaSeconds : FVector2D::ZeroVector;
        VelocityAccel = FMath::Vector2DInterpTo(VelocityAccel, InstAccel, DeltaSeconds, 10.0f);

        const float Speed = SmoothedVelocity.Size();
        if (Speed > 18.0f)
        {
            const float TargetDirDeg = FMath::RadiansToDegrees(FMath::Atan2(SmoothedVelocity.Y, SmoothedVelocity.X));
            if (MoveAlpha < 0.08f || FVector2D::DotProduct(PrevSmoothed, SmoothedVelocity) < 0.f)
            {
                SmoothedDirectionDeg = TargetDirDeg;
            }
            else
            {
                const float DeltaDeg = FMath::FindDeltaAngleDegrees(SmoothedDirectionDeg, TargetDirDeg);
                SmoothedDirectionDeg = FMath::UnwindDegrees(
                    SmoothedDirectionDeg + DeltaDeg * FMath::Clamp(DeltaSeconds * 24.0f, 0.0f, 1.0f));
            }
        }

        const float TargetMoveAlpha = FMath::SmoothStep(10.0f, 75.0f, Speed);
        MoveAlpha = FMath::FInterpTo(MoveAlpha, TargetMoveAlpha, DeltaSeconds, 22.0f);

        const float TargetRunAlpha = (bCrouching || bGuarding)
            ? 0.0f
            : FMath::Max(bSprinting ? FMath::SmoothStep(210.0f, 410.0f, Speed) : 0.0f,
                FMath::SmoothStep(320.0f, 490.0f, Speed));
        RunAlpha = FMath::FInterpTo(RunAlpha, TargetRunAlpha, DeltaSeconds, 11.0f);
        CrouchAlpha = FMath::FInterpTo(CrouchAlpha, bCrouching ? 1.0f : 0.0f, DeltaSeconds, 13.0f);
        GuardAlpha = FMath::FInterpTo(GuardAlpha, bGuarding ? 1.0f : 0.0f, DeltaSeconds, 14.0f);

        IdleTime += EffectiveDelta;
        GuardTime += EffectiveDelta;
        CrouchIdleTime += EffectiveDelta;

        // Natural stride rates matching each mocap loop length instead of scrubbing at arbitrary speed.
        const float WalkCycleHz = Speed > 12.0f ? FMath::Clamp(Speed / 215.0f, 0.45f, 1.55f) / 1.50f : 0.0f;
        const float RunCycleHz = Speed > 12.0f ? FMath::Clamp(Speed / 430.0f, 0.70f, 1.45f) / 1.45f : 0.0f;
        const float CrouchCycleHz = Speed > 10.0f ? FMath::Clamp(Speed / 145.0f, 0.50f, 1.45f) / 1.85f : 0.0f;
        // The pack travels 180 and 339 cm per forward walking and running cycle.
        const float Rate = FMath::Lerp(Speed / 180.f, Speed / 339.f, RunAlpha);
        WalkPhase = FMath::Fmod(WalkPhase + EffectiveDelta * (bPack ? Rate : WalkCycleHz), 1.0f);
        RunPhase = bPack ? WalkPhase : FMath::Fmod(RunPhase + EffectiveDelta * RunCycleHz, 1.0f);
        CrouchPhase = FMath::Fmod(CrouchPhase + EffectiveDelta * CrouchCycleHz, 1.0f);

        if (Active.Clip)
        {
            // Let the defender flinch immediately while the striking limb holds contact.
            Active.Elapsed += bHitStopShake ? DeltaSeconds : EffectiveDelta;
            if (!Active.bLooping && !Active.bHoldAtEnd && ActionFadeOutDuration <= 0.0f &&
                Active.Elapsed >= Active.Duration - FMath::Min(ActionBlendOut, Active.Duration * .32f))
            {
                ActionFadeOutDuration = FMath::Max(.035f, Active.Duration - Active.Elapsed);
                ActionFadeOutTimer = ActionFadeOutDuration * FMath::Clamp(ActionAlpha, 0.05f, 1.0f);
            }
        }
        if (Outgoing.Clip)
        {
            Outgoing.Elapsed += EffectiveDelta;
        }

        if (CrossFadeTimer > 0.0f)
        {
            CrossFadeTimer = FMath::Max(0.0f, CrossFadeTimer - DeltaSeconds);
        }

        if (ActionFadeOutDuration > 0.0f)
        {
            ActionFadeOutTimer = FMath::Max(0.0f, ActionFadeOutTimer - DeltaSeconds);
            ActionAlpha = SmoothCubic01(ActionFadeOutTimer / ActionFadeOutDuration);
            if (ActionFadeOutTimer <= KINDA_SMALL_NUMBER)
            {
                Active = FActionSlotState{};
                Outgoing = FActionSlotState{};
                ActionFadeOutDuration = 0.0f;
                ActionAlpha = 0.0f;
            }
        }
        else if (Active.Clip)
        {
            const float BlendInProgress = CrossFadeDuration > KINDA_SMALL_NUMBER
                ? 1.0f - (CrossFadeTimer / CrossFadeDuration) : 1.0f;
            ActionAlpha = FMath::Lerp(OutgoingBaseAlpha, 1.0f, SmoothCubic01(BlendInProgress));
        }
        else
        {
            ActionAlpha = 0.0f;
        }
    }

    void EnsureBoneMasks(const FBoneContainer& BoneContainer)
    {
        const uint16 Serial = BoneContainer.GetSerialNumber();
        if (CachedBoneSerial == Serial && !UpperBodyWeights.IsEmpty())
        {
            return;
        }
        CachedBoneSerial = Serial;
        const int32 NumCompact = BoneContainer.GetCompactPoseNumBones();
        UpperBodyWeights.Init(0.0f, NumCompact);
        Fingers.Reset();

        const FReferenceSkeleton& RefSkel = BoneContainer.GetReferenceSkeleton();
        const auto Index = [&](FName Name)
        {
            const int32 MeshIndex = RefSkel.FindBoneIndex(Name);
            return MeshIndex == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE)
                : BoneContainer.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
        };
        Head = Index(TEXT("head"));
        LeftFoot = Index(TEXT("foot_l"));
        RightFoot = Index(TEXT("foot_r"));
        LeftHand = Index(TEXT("hand_l"));
        RightHand = Index(TEXT("hand_r"));
        int32 SpineSkelIdx = RefSkel.FindBoneIndex(TEXT("spine_01"));
        if (SpineSkelIdx == INDEX_NONE)
        {
            SpineSkelIdx = RefSkel.FindBoneIndex(TEXT("spine_02"));
        }
        const int32 Spine2SkelIdx = RefSkel.FindBoneIndex(TEXT("spine_02"));
        const int32 PelvisSkelIdx = RefSkel.FindBoneIndex(TEXT("pelvis"));

        PelvisCompactIdx = PelvisSkelIdx != INDEX_NONE
            ? BoneContainer.MakeCompactPoseIndex(FMeshPoseBoneIndex(PelvisSkelIdx)) : FCompactPoseBoneIndex(INDEX_NONE);
        Spine1CompactIdx = SpineSkelIdx != INDEX_NONE
            ? BoneContainer.MakeCompactPoseIndex(FMeshPoseBoneIndex(SpineSkelIdx)) : FCompactPoseBoneIndex(INDEX_NONE);
        Spine2CompactIdx = Spine2SkelIdx != INDEX_NONE
            ? BoneContainer.MakeCompactPoseIndex(FMeshPoseBoneIndex(Spine2SkelIdx)) : FCompactPoseBoneIndex(INDEX_NONE);

        for (int32 CompactIdx = 0; CompactIdx < NumCompact; ++CompactIdx)
        {
            const int32 SkelIdx = BoneContainer.MakeMeshPoseIndex(FCompactPoseBoneIndex(CompactIdx)).GetInt();
            if (SkelIdx == INDEX_NONE) continue;
            const FString Name = RefSkel.GetBoneName(SkelIdx).ToString();
            if (Name.StartsWith(TEXT("thumb_")) || Name.StartsWith(TEXT("index_")) ||
                Name.StartsWith(TEXT("middle_")) || Name.StartsWith(TEXT("ring_")) || Name.StartsWith(TEXT("pinky_")))
            {
                Fingers.Add(FCompactPoseBoneIndex(CompactIdx));
            }
            bool bIsUpper = false;
            int32 Cursor = SkelIdx;
            while (Cursor != INDEX_NONE)
            {
                if (Cursor == SpineSkelIdx)
                {
                    bIsUpper = true;
                    break;
                }
                Cursor = RefSkel.GetParentIndex(Cursor);
            }
            if (bIsUpper)
            {
                UpperBodyWeights[CompactIdx] = 1.0f;
            }
        }
    }

    void EvaluateStandingLocomotionPose(FPoseContext& OutPose, FPoseContext* CombatIdlePose)
    {
        const USkeleton* ReqSkel = OutPose.Pose.GetBoneContainer().GetSkeletonAsset();
        if (WalkRingCount > 0)
        {
            if (!EvaluateDirectionalRing(WalkRing, SmoothedDirectionDeg, WalkPhase, ReqSkel, OutPose))
            {
                OutPose.ResetToRefPose();
                return;
            }
            if (RunAlpha > 0.01f && RunRingCount > 0)
            {
                FPoseContext RunPose(OutPose);
                if (EvaluateDirectionalRing(RunRing, SmoothedDirectionDeg, RunPhase, ReqSkel, RunPose))
                {
                    BlendPoses(OutPose, RunPose, RunAlpha);
                }
            }
            // Keep fighter fists subtly raised while walking/sidestepping; release arms for full stride when sprinting.
            const float CombatPostureAlpha = 0.67f * (1.0f - RunAlpha) * (1.0f - GuardAlpha) * MoveAlpha;
            if (!bPack && CombatPostureAlpha > 0.02f && CombatIdlePose)
            {
                TArray<float> UpperWeights;
                UpperWeights.SetNumUninitialized(UpperBodyWeights.Num());
                for (int32 i = 0; i < UpperBodyWeights.Num(); ++i)
                {
                    UpperWeights[i] = UpperBodyWeights[i] * CombatPostureAlpha;
                }
                BlendPosesPerBone(OutPose, *CombatIdlePose, UpperWeights);
            }
            return;
        }

        if (!Locomotion || Locomotion->GetSkeleton() != ReqSkel)
        {
            OutPose.ResetToRefPose();
            return;
        }

        const float Speed = SmoothedVelocity.Size();
        const float Direction = Speed > 5.0f ? SmoothedDirectionDeg : 0.0f;
        const FBlendParameter& FirstParam = Locomotion->GetBlendParameter(0);
        const bool bDirectionFirst = FirstParam.DisplayName.Contains(TEXT("Direction"));
        const FVector BlendInput(bDirectionFirst ? Direction : Speed, bDirectionFirst ? Speed : Direction, 0.0f);

        TArray<FBlendSampleData> Samples;
        if (!Locomotion->GetSamplesFromBlendInput(BlendInput, Samples, CachedTriangulationIndex, true) || Samples.IsEmpty())
        {
            OutPose.ResetToRefPose();
            return;
        }

        const float Phase = FMath::Lerp(WalkPhase, RunPhase, RunAlpha);
        for (FBlendSampleData& Sample : Samples)
        {
            if (Sample.Animation)
            {
                Sample.Time = Phase * Sample.Animation->GetPlayLength();
            }
        }
        FAnimationPoseData PoseData(OutPose);
        const FAnimExtractContext Extract(static_cast<double>(IdleTime), false);
        Locomotion->GetAnimationPose(Samples, Extract, PoseData);
    }

    void EvaluateCrouchPose(FPoseContext& OutPose)
    {
        const USkeleton* ReqSkel = OutPose.Pose.GetBoneContainer().GetSkeletonAsset();
        if (CrouchIdle && CrouchIdle->GetSkeleton() == ReqSkel)
        {
            EvaluateClipPose(CrouchIdle, CrouchIdleTime, true, OutPose);
        }
        else
        {
            OutPose.ResetToRefPose();
        }

        const float CrouchMoveAlpha = FMath::SmoothStep(8.0f, 60.0f, static_cast<float>(SmoothedVelocity.Size()));
        if (CrouchMoveAlpha > 0.01f && CrouchRingCount > 0)
        {
            FPoseContext CrouchMovePose(OutPose);
            if (EvaluateDirectionalRing(CrouchRing, SmoothedDirectionDeg, CrouchPhase, ReqSkel, CrouchMovePose))
            {
                BlendPoses(OutPose, CrouchMovePose, CrouchMoveAlpha);
            }
        }
    }

    static FTransform Component(const FCompactPose& Pose, FCompactPoseBoneIndex Bone)
    {
        FTransform Result = Pose[Bone];
        for (auto Parent = Pose.GetParentBoneIndex(Bone); Parent.IsValid(); Parent = Pose.GetParentBoneIndex(Parent))
        {
            Result *= Pose[Parent];
        }
        return Result;
    }

    static void Rotate(FCompactPose& Pose, FCompactPoseBoneIndex Bone, const FRotator& Delta)
    {
        if (!Bone.IsValid()) return;
        const auto Parent = Pose.GetParentBoneIndex(Bone);
        if (!Parent.IsValid()) return;
        const FQuat Basis = Component(Pose, Parent).GetRotation();
        Pose[Bone].SetRotation((Basis.Inverse() * Delta.Quaternion() * Basis * Pose[Bone].GetRotation()).GetNormalized());
    }

    // Solve in mesh space (+Y forward), keeping each skeleton's original arm lengths and wrist pose.
    static void PlaceLimb(FCompactPose& Pose, FCompactPoseBoneIndex Hand, FVector Target, float Weight, bool bLeg = false)
    {
        if (!Hand.IsValid() || Weight < .001f) return;
        const auto Elbow = Pose.GetParentBoneIndex(Hand);
        if (!Elbow.IsValid()) return;
        const auto Arm = Pose.GetParentBoneIndex(Elbow);
        if (!Arm.IsValid()) return;
        const auto Shoulder = Pose.GetParentBoneIndex(Arm);
        if (!Shoulder.IsValid()) return;
        const FTransform Basis = Component(Pose, Shoulder);
        FTransform Upper = Pose[Arm] * Basis;
        FTransform Lower = Pose[Elbow] * Upper;
        FTransform Wrist = Pose[Hand] * Lower;
        const FVector Pole = Upper.GetLocation() + (bLeg ? FVector(12, 36, 70)
            : FVector(Upper.GetLocation().X > 0 ? 18 : -18, 8, -65));
        AnimationCore::SolveTwoBoneIK(Upper, Lower, Wrist, Pole, Target, false, 1., 1.);
        const auto BlendRotation = [&](FCompactPoseBoneIndex Bone, const FTransform& Child, const FTransform& Parent)
        {
            const FQuat Goal = Parent.GetRotation().Inverse() * Child.GetRotation();
            Pose[Bone].SetRotation(FQuat::Slerp(Pose[Bone].GetRotation(), Goal, Weight).GetNormalized());
        };
        BlendRotation(Arm, Upper, Basis);
        BlendRotation(Elbow, Lower, Upper);
    }

    void ReadyHands(FCompactPose& Pose, float Weight) const
    {
        if (!Head.IsValid() || Weight < .001f) return;
        const FVector Chin = Component(Pose, Head).GetLocation();
        const float Pump = FMath::Sin(IdleTime * 4.7f);
        PlaceLimb(Pose, LeftHand, Chin + FVector(17, 35 - 12 * GuardAlpha, -12 + 10 * GuardAlpha + Pump), Weight);
        PlaceLimb(Pose, RightHand, Chin + FVector(-17, 21, -7 + 8 * GuardAlpha - Pump), Weight);
    }

    void ShapeAction(FPoseContext& Pose, const FActionSlotState& Slot) const
    {
        using A = EBackyardAction;
        const A Action = Slot.Motion.Action;
        if (Slot.Motion.bPack)
        {
            // Keep the original anticipation and recovery. Adapt only the
            // contact window to the actual spacing of the two fighters.
            if (Slot.Motion.Contact > 0.f)
            {
                const float Offset = Slot.Elapsed - Slot.Motion.Contact;
                const float Weight = 1.f - SmoothCubic01(FMath::Abs(Offset) /
                    (Offset < 0.f ? Slot.Motion.Contact * .72f : Slot.Duration * .34f));
                const bool bKick = Action == A::Kick;
                const auto Tip = bKick ? (Slot.Motion.bLeftHand ? LeftFoot : RightFoot) : (Slot.Motion.bLeftHand ? LeftHand : RightHand);
                if (Tip.IsValid() && Weight > .001f)
                {
                    FVector Goal = Component(Pose.Pose, Tip).GetLocation();
                    Goal.X = FMath::Clamp(Goal.X, double(Lateral) - 7., double(Lateral) + 7.);
                    const float Reach = Distance + 2.f * StanceOffset - (bKick ? 18.f : 22.f);
                    Goal.Y = FMath::Clamp(double(Reach), Goal.Y - 24., Goal.Y + 18.);
                    PlaceLimb(Pose.Pose, Tip, Goal, Weight * (bKick ? .56f : .84f), bKick);
                }
            }
            return;
        }
        const float T = FMath::Clamp(Slot.Elapsed / Slot.Duration, 0.f, 1.f);
        // Keep the lower stance through a short jab or flinch. The source
        // lunges swap the lead foot even if the opponent is already in reach.
        if ((Action == A::LightStrike || Action == A::HitStun || Action == A::BlockRecoil) &&
            CombatIdle && CombatIdle->GetSkeleton() == Pose.Pose.GetBoneContainer().GetSkeletonAsset())
        {
            FPoseContext Stance(Pose);
            EvaluateClipPose(CombatIdle, 0.f, false, Stance);
            const float Hold = Action == A::LightStrike ? .72f : .88f;
            for (int32 I = 0; I < UpperBodyWeights.Num(); ++I)
            {
                if (UpperBodyWeights[I] == 0.f)
                {
                    const FCompactPoseBoneIndex Bone(I);
                    Pose.Pose[Bone].BlendWith(Stance.Pose[Bone], Hold);
                }
            }
        }
        // Center the retargeted hips before solving reach, so that a correction
        // to the stance cannot move an already-placed wrist off its target.
        if (PelvisCompactIdx.IsValid() && Action != A::Knockout && Action != A::Knockdown && Action != A::GetUp)
        {
            const FVector Hip = Component(Pose.Pose, PelvisCompactIdx).GetLocation();
            Pose.Pose[FCompactPoseBoneIndex(0)].AddToTranslation(FVector(
                FMath::Clamp(Hip.X, -9., 9.) - Hip.X, FMath::Clamp(Hip.Y, -10., 7.) - Hip.Y, 0));
        }
        const float Arc = FMath::Sin(PI * T);
        const float ContactWeight = Slot.Motion.Contact > 0.f ?
            SmoothCubic01(Slot.Elapsed / Slot.Motion.Contact) *
            (1.f - SmoothCubic01((Slot.Elapsed - Slot.Motion.Contact) / (.42f * Slot.Duration))) : 0.f;
        const float Reach = FMath::Clamp(Distance - 17.f, 45.f, 106.f);
        if (Action == A::Dodge)
        {
            const auto Dir = Slot.Motion.Direction;
            const float Side = Dir == EBackyardDodgeDirection::Left ? -1.f :
                (Dir == EBackyardDodgeDirection::Right ? 1.f : 0.f);
            const float Dip = Dir == EBackyardDodgeDirection::Back ? -10.f : 15.f;
            Rotate(Pose.Pose, Spine1CompactIdx, FRotator(-Side * 16 * Arc, -Side * 12 * Arc, Dip * Arc));
            Rotate(Pose.Pose, Head, FRotator(Side * 8 * Arc, Side * 8 * Arc, -Dip * .55f * Arc));
            ReadyHands(Pose.Pose, .94f);
        }
        else if (Action == A::CounterStrike && Head.IsValid() && Slot.Motion.Contact > 0.f)
        {
            const float Phase = Slot.Elapsed / Slot.Motion.Contact;
            const float Rise = SmoothCubic01((Phase - .28f) / .84f);
            const float Release = 1.f - SmoothCubic01((Phase - 1.05f) / 1.30f);
            Rotate(Pose.Pose, Spine1CompactIdx, FRotator(0, (12 - 26 * Rise) * Release, (14 - 21 * Rise) * Release));
            const FVector Chin = Component(Pose.Pose, Head).GetLocation();
            PlaceLimb(Pose.Pose, LeftHand, FVector(4, FMath::Lerp(Chin.Y + 16., double(Reach - 10.f), Rise), Chin.Z - 49 + 45 * Rise), Release);
            PlaceLimb(Pose.Pose, RightHand, Chin + FVector(-17, 19, -8), .90f);
        }
        else if (Action == A::HitStun || Action == A::HeavyHitStun || Action == A::BlockRecoil)
        {
            const float Strength = Action == A::HeavyHitStun ? 1.f : (Action == A::BlockRecoil ? .28f : .62f);
            const float Snap = Strength * SmoothCubic01(T / .14f) * (1.f - SmoothCubic01((T - .14f) / .66f));
            Rotate(Pose.Pose, Spine2CompactIdx, FRotator(0, 11 * Slot.Motion.Side * Snap, -9 * Snap));
            Rotate(Pose.Pose, Head, FRotator(0, 17 * Slot.Motion.Side * Snap, -14 * Snap));
            ReadyHands(Pose.Pose, Action == A::BlockRecoil ? .95f : .48f);
        }
        else if (Action == A::Kick)
        {
            ReadyHands(Pose.Pose, .78f);
            PlaceLimb(Pose.Pose, LeftFoot, FVector(5, Reach, 89), ContactWeight, true);
        }
        else if (Slot.Motion.Contact > 0.f && Head.IsValid())
        {
            const bool bLeft = Slot.Motion.bLeftHand;
            const FVector Chin = Component(Pose.Pose, Head).GetLocation();
            PlaceLimb(Pose.Pose, bLeft ? LeftHand : RightHand, FVector(bLeft ? 4 : -4, Reach,
                Action == A::HeavyStrike ? 145 : 139), ContactWeight);
            PlaceLimb(Pose.Pose, bLeft ? RightHand : LeftHand, Chin + FVector(bLeft ? -17 : 17, 23, -10), .80f);
        }
    }

    bool Evaluate(FPoseContext& Output) override
    {
        const FBoneContainer& BoneContainer = Output.Pose.GetBoneContainer();
        const USkeleton* ReqSkel = BoneContainer.GetSkeletonAsset();
        if (!ReqSkel)
        {
            Output.ResetToRefPose();
            return true;
        }
        EnsureBoneMasks(BoneContainer);

        if (bBagPreview && CombatIdle && CombatIdle->GetSkeleton() == ReqSkel)
        {
            EvaluateClipPose(CombatIdle, IdleTime + .41f, true, Output);
            // Swing the forearm in front of the shoulder bag while still following the idle.
            if (LeftHand.IsValid())
            {
                const auto Elbow = Output.Pose.GetParentBoneIndex(LeftHand);
                if (Elbow.IsValid())
                {
                    Rotate(Output.Pose, Output.Pose.GetParentBoneIndex(Elbow), FRotator(0, 0, -12));
                    Rotate(Output.Pose, Elbow, FRotator(0, 0, -13));
                }
            }
            return true;
        }

        // 1. Standing base: Combat stance idle cross-faded with phase-locked 8-way Walk <-> Run rings
        FPoseContext BasePose(Output);
        EvaluateClipPose(CombatIdle, bPack ? IdleTime : 0.f, bPack, BasePose);
        const bool bValidCombatIdle = CombatIdle && CombatIdle->GetSkeleton() == ReqSkel;

        if (MoveAlpha > 0.01f)
        {
            FPoseContext MovePose(Output);
            EvaluateStandingLocomotionPose(MovePose, bValidCombatIdle ? &BasePose : nullptr);
            if (!bValidCombatIdle)
            {
                BasePose.Pose.CopyBonesFrom(MovePose.Pose);
                BasePose.Curve.CopyFrom(MovePose.Curve);
            }
            else
            {
                BlendPoses(BasePose, MovePose, MoveAlpha);
            }
        }

        // 2. Crouch stance + 8-way crouch footwork
        if (CrouchAlpha > 0.005f && (CrouchIdle || CrouchRingCount > 0))
        {
            FPoseContext CrouchPose(Output);
            EvaluateCrouchPose(CrouchPose);
            BlendPoses(BasePose, CrouchPose, CrouchAlpha);
        }

        // 3. Layered Guard stance: upper body raises guard while moving/crouching legs keep stepping
        if (GuardAlpha > 0.005f && GuardClip && GuardClip->GetSkeleton() == ReqSkel)
        {
            FPoseContext GuardPose(Output);
            EvaluateClipPose(GuardClip, GuardTime, true, GuardPose);

            const int32 NumCompact = BoneContainer.GetCompactPoseNumBones();
            TArray<float> LayerWeights;
            LayerWeights.SetNumUninitialized(NumCompact);
            for (int32 i = 0; i < NumCompact; ++i)
            {
                LayerWeights[i] = UpperBodyWeights[i] * GuardAlpha;
            }
            BlendPosesPerBone(BasePose, GuardPose, LayerWeights);
        }

        // 4. Athletic speed lean + acceleration cut-bank on spine
        const float LeanWeight = (1.0f - ActionAlpha) * FMath::Max(MoveAlpha, 0.25f * RunAlpha);
        if (LeanWeight > 0.02f && Spine1CompactIdx.IsValid() && BasePose.Pose.IsValidIndex(Spine1CompactIdx))
        {
            const float SpeedNorm = FMath::Max(TargetMaxSpeed, 150.0f);
            const FVector2D NormVel = SmoothedVelocity / SpeedNorm;
            const FVector2D NormAccel = VelocityAccel / 950.0f;
            const float MaxPitch = FMath::Lerp(4.5f, 9.5f, RunAlpha);
            const float MaxRoll = FMath::Lerp(5.0f, 8.5f, RunAlpha);
            const float PitchDeg = FMath::Clamp(NormVel.X + 0.35f * NormAccel.X, -1.2f, 1.2f) * MaxPitch * LeanWeight;
            const float RollDeg = FMath::Clamp(NormVel.Y + 0.40f * NormAccel.Y, -1.2f, 1.2f) * MaxRoll * LeanWeight;
            ApplyLocalBoneRotation(BasePose, Spine1CompactIdx, FRotator(PitchDeg * 0.65f, 0.0f, RollDeg * 0.65f));
            ApplyLocalBoneRotation(BasePose, Spine2CompactIdx, FRotator(PitchDeg * 0.35f, 0.0f, RollDeg * 0.35f));
        }

        // Keep the chest breathing above the stepping hips, with a quieter counter-motion at the head.
        const float Breath = FMath::Sin(IdleTime * 3.8f);
        const float Shift = FMath::Sin(IdleTime * 5.2f) * (1.f - MoveAlpha);
        // A small transfer between the lead and rear legs. Keep the foot
        // positions and rotations from the stance as the pelvis sinks.
        const float Stance = bPack ? 0.f : (1.f - MoveAlpha) * (1.f - CrouchAlpha) * (1.f - GuardAlpha * .55f);
        if (Stance > .01f && LeftFoot.IsValid() && RightFoot.IsValid() && PelvisCompactIdx.IsValid())
        {
            const FTransform L = Component(BasePose.Pose, LeftFoot);
            const FTransform R = Component(BasePose.Pose, RightFoot);
            BasePose.Pose[FCompactPoseBoneIndex(0)].AddToTranslation(
                FVector(Shift * 1.2f, Shift * 2.7f, -1.6f + 1.35f * FMath::Sin(IdleTime * 10.4f)) * Stance);
            const auto Plant = [&](FCompactPoseBoneIndex Foot, const FTransform& Anchor)
            {
                const auto Knee = BasePose.Pose.GetParentBoneIndex(Foot);
                if (!Knee.IsValid()) return;
                const auto Thigh = BasePose.Pose.GetParentBoneIndex(Knee);
                if (!Thigh.IsValid()) return;
                const FTransform Hip = Component(BasePose.Pose, Thigh);
                FTransform Upper = Hip;
                FTransform Lower = Component(BasePose.Pose, Knee);
                FTransform End = Component(BasePose.Pose, Foot);
                const FVector Pole = Lower.GetLocation() + (Lower.GetLocation() -
                    (Hip.GetLocation() + End.GetLocation()) * .5) * 3.;
                AnimationCore::SolveTwoBoneIK(Upper, Lower, End, Pole, Anchor.GetLocation(), false, 1., 1.);
                auto& Bone = BasePose.Pose[Thigh];
                Bone.SetRotation((Bone.GetRotation() * Hip.GetRotation().Inverse() * Upper.GetRotation()).GetNormalized());
                BasePose.Pose[Knee].SetRotation((Upper.GetRotation().Inverse() * Lower.GetRotation()).GetNormalized());
                BasePose.Pose[Foot].SetRotation((Lower.GetRotation().Inverse() * Anchor.GetRotation()).GetNormalized());
            };
            Plant(LeftFoot, L);
            Plant(RightFoot, R);
        }
        if (!bPack)
        {
            Rotate(BasePose.Pose, Spine1CompactIdx, FRotator(1.7f * Shift, 2.4f * Shift, 4.f + 1.6f * Breath));
            Rotate(BasePose.Pose, Head, FRotator(-Shift, -2.f * Shift, -Breath));
            ReadyHands(BasePose.Pose, .98f - RunAlpha * .65f);
        }

        // 5. 2-slot smooth cross-faded Action layer (strikes, kicks, counters, dodges/rolls/dash, hit-reacts, falls, get-up)
        if (ActionAlpha > 0.005f && Active.IsValidFor(ReqSkel))
        {
            FPoseContext ActionPose(Output);
            EvaluateClipPose(Active.Clip, Active.GetSampleTime(), Active.bLooping, ActionPose);
            ShapeAction(ActionPose, Active);

            if (CrossFadeTimer > 0.0f && CrossFadeDuration > KINDA_SMALL_NUMBER && Outgoing.IsValidFor(ReqSkel))
            {
                const float CrossAlpha = SmoothCubic01(1.0f - (CrossFadeTimer / CrossFadeDuration));
                FPoseContext OutgoingPose(Output);
                EvaluateClipPose(Outgoing.Clip, Outgoing.GetSampleTime(), Outgoing.bLooping, OutgoingPose);
                ShapeAction(OutgoingPose, Outgoing);
                BlendPoses(OutgoingPose, ActionPose, CrossAlpha);
                ActionPose.Pose.CopyBonesFrom(OutgoingPose.Pose);
                ActionPose.Curve.CopyFrom(OutgoingPose.Curve);
            }

            if (ActionAlpha >= 0.995f)
            {
                Output.Pose.CopyBonesFrom(ActionPose.Pose);
                Output.Curve.CopyFrom(ActionPose.Curve);
            }
            else
            {
                BlendPoses(BasePose, ActionPose, ActionAlpha);
                Output.Pose.CopyBonesFrom(BasePose.Pose);
                Output.Curve.CopyFrom(BasePose.Curve);
            }
        }
        else
        {
            Output.Pose.CopyBonesFrom(BasePose.Pose);
            Output.Curve.CopyFrom(BasePose.Curve);
        }

        // UE4 hand chains can leave the thumb splayed on the modular bodies.
        // Retain the roster's closed grip, releasing it on falls and get-ups.
        if (bPack && Fists && Fists->GetSkeleton() == ReqSkel)
        {
            FPoseContext Grip(Output);
            EvaluateClipPose(Fists, 0.f, false, Grip);
            const float Weight = Active.bHoldAtEnd || Active.Motion.Action == EBackyardAction::GetUp
                ? 1.f - ActionAlpha : 1.f;
            for (const auto Bone : Fingers)
            {
                Output.Pose[Bone].SetRotation(FQuat::Slerp(Output.Pose[Bone].GetRotation(),
                    Grip.Pose[Bone].GetRotation(), Weight).GetNormalized());
            }
        }

        if (bPack && PelvisCompactIdx.IsValid())
        {
            // Each model takes half the spacing correction. Leave gameplay
            // positions untouched and release the offset on grounded poses.
            const float Standing = Active.bHoldAtEnd || Active.Motion.Action == EBackyardAction::GetUp
                ? 1.f - ActionAlpha : 1.f;
            Output.Pose[FCompactPoseBoneIndex(0)].AddToTranslation(FVector(0, -StanceOffset * Standing, 0));
        }

        // 6. Damped impact vibration on pelvis during hit-stop freeze-frames
        if (HitStopRemaining > 0.0f && bHitStopShake && HitStopDuration > KINDA_SMALL_NUMBER &&
            PelvisCompactIdx.IsValid() && Output.Pose.IsValidIndex(PelvisCompactIdx))
        {
            const float Decay = HitStopRemaining / HitStopDuration;
            const float Phase = (HitStopDuration - HitStopRemaining) * 95.0f;
            const float JitterY = FMath::Sin(Phase) * 2.2f * Decay;
            const float JitterZ = FMath::Cos(Phase * 1.3f) * 1.1f * Decay;
            FTransform PelvisT = Output.Pose[PelvisCompactIdx];
            PelvisT.AddToTranslation(FVector(0.0f, JitterY, JitterZ));
            Output.Pose[PelvisCompactIdx] = PelvisT;
        }

        return true;
    }

private:
    UBlendSpace* Locomotion = nullptr;
    bool bPack = false;
    const UBlendSpace* CachedLocomotion = nullptr;
    UAnimSequenceBase* CombatIdle = nullptr;
    UAnimSequenceBase* Fists = nullptr;
    TArray<FCompactPoseBoneIndex> Fingers;
    UAnimSequenceBase* GuardClip = nullptr;
    UAnimSequenceBase* CrouchIdle = nullptr;
    UAnimSequenceBase* WalkRing[8] = {};
    UAnimSequenceBase* RunRing[8] = {};
    UAnimSequenceBase* CrouchRing[8] = {};
    int32 WalkRingCount = 0;
    int32 RunRingCount = 0;
    int32 CrouchRingCount = 0;

    FVector2D TargetLocalVelocity = FVector2D::ZeroVector;
    FVector2D SmoothedVelocity = FVector2D::ZeroVector;
    FVector2D VelocityAccel = FVector2D::ZeroVector;
    float Distance = 100.f;
    float Lateral = 0.f;
    float StanceOffset = 0.f;
    float TargetMaxSpeed = 300.0f;
    bool bGuarding = false;
    bool bCrouching = false;
    bool bSprinting = false;

    bool bBagPreview = false;
    float IdleTime = 0.0f;
    float GuardTime = 0.0f;
    float CrouchIdleTime = 0.0f;
    float WalkPhase = 0.0f;
    float RunPhase = 0.0f;
    float CrouchPhase = 0.0f;
    float SmoothedDirectionDeg = 0.0f;
    float MoveAlpha = 0.0f;
    float RunAlpha = 0.0f;
    float CrouchAlpha = 0.0f;
    float GuardAlpha = 0.0f;

    FActionSlotState Active;
    FActionSlotState Outgoing;
    float ActionAlpha = 0.0f;
    float ActionBlendOut = 0.16f;
    float ActionFadeOutDuration = 0.0f;
    float ActionFadeOutTimer = 0.0f;
    float CrossFadeDuration = 0.0f;
    float CrossFadeTimer = 0.0f;
    float OutgoingBaseAlpha = 0.0f;

    float HitStopRemaining = 0.0f;
    float HitStopDuration = 0.0f;
    bool bHitStopShake = false;

    int32 CachedTriangulationIndex = INDEX_NONE;
    uint16 CachedBoneSerial = 0;
    TArray<float> UpperBodyWeights;
    FCompactPoseBoneIndex LeftFoot{INDEX_NONE}, RightFoot{INDEX_NONE};
    FCompactPoseBoneIndex Head{INDEX_NONE}, LeftHand{INDEX_NONE}, RightHand{INDEX_NONE};
    FCompactPoseBoneIndex PelvisCompactIdx{INDEX_NONE};
    FCompactPoseBoneIndex Spine1CompactIdx{INDEX_NONE};
    FCompactPoseBoneIndex Spine2CompactIdx{INDEX_NONE};
};

float UBackyardFighterAnimInstance::GetGuardWeight() const
{
    return GetProxyOnGameThread<FBackyardFighterAnimInstanceProxy>().GetGuardAlpha();
}

void UBackyardFighterAnimInstance::SetBaseAssets(UBlendSpace* InLocomotion, UAnimSequenceBase* InCombatIdle,
    UAnimSequenceBase* InGuard)
{
    LocomotionBlendSpace = InLocomotion;
    CombatIdleClip = InCombatIdle;
    GuardClip = InGuard;
}

void UBackyardFighterAnimInstance::SetCrouchAssets(UAnimSequenceBase* InCrouchIdle,
    const TArray<UAnimSequenceBase*>& InCrouchDirections8)
{
    CrouchIdleClip = InCrouchIdle;
    CrouchDirectionClips.SetNumZeroed(8);
    for (int32 i = 0; i < 8 && i < InCrouchDirections8.Num(); ++i)
    {
        CrouchDirectionClips[i] = InCrouchDirections8[i];
    }
}

void UBackyardFighterAnimInstance::SetMovementState(const FVector2D& InLocalVelocity, float InMaxSpeed, bool bInGuarding,
    bool bInCrouching, bool bInSprinting)
{
    TargetLocalVelocity = InLocalVelocity;
    TargetMaxSpeed = InMaxSpeed;
    bTargetGuarding = bInGuarding;
    bTargetCrouching = bInCrouching;
    bTargetSprinting = bInSprinting;
}

void UBackyardFighterAnimInstance::PlayAction(UAnimSequenceBase* InClip, float InDuration, float InElapsed,
    FBackyardMotion Motion, bool bLooping, float InBlendIn, float InBlendOut, bool bHoldAtEnd)
{
    QueuedActionClip = InClip;
    PendingDuration = InDuration;
    PendingElapsed = InElapsed;
    PendingMotion = Motion;
    bPendingLooping = bLooping;
    bPendingHoldAtEnd = bHoldAtEnd;
    PendingBlendIn = InBlendIn;
    PendingBlendOut = InBlendOut;
    bHasPendingAction = true;
    bHasPendingClear = false;
}

void UBackyardFighterAnimInstance::ClearAction(float InBlendOut)
{
    bHasPendingAction = false;
    bHasPendingClear = true;
    PendingClearBlendOut = InBlendOut;
}

void UBackyardFighterAnimInstance::TriggerHitStop(float DurationSeconds, bool bShake)
{
    bHasPendingHitStop = true;
    PendingHitStopDuration = DurationSeconds;
    bPendingHitStopShake = bShake;
}

void UBackyardFighterAnimInstance::ResetRuntimeState()
{
    bHasPendingReset = true;
    bHasPendingAction = false;
    bHasPendingClear = false;
    bHasPendingHitStop = false;
}

FAnimInstanceProxy* UBackyardFighterAnimInstance::CreateAnimInstanceProxy()
{
    return new FBackyardFighterAnimInstanceProxy(this);
}

void UBackyardFighterAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy)
{
    delete InProxy;
}
