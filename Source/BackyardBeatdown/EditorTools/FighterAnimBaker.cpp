#include "FighterAnimBaker.h"

#include "../Data/MoveDataAsset.h"
#include "../SimCore/Types/SimTypes.h"
#include "Animation/AnimSequence.h"

bool UFighterAnimBaker::BakeMoveRootMotion(UMoveDataAsset* MoveAsset)
{
#if WITH_EDITOR
    if (!MoveAsset || !MoveAsset->AnimSequence || !FMath::IsFinite(MoveAsset->RootMotionYawOffset))
    {
        return false;
    }
    const UAnimSequence& Sequence = *MoveAsset->AnimSequence;
    const double Length = Sequence.GetPlayLength();
    if (Length <= 0.0)
    {
        return false;
    }
    const int32 Count = FMath::CeilToInt(Length * kSimTickRate);
    TArray<FRootMotionFrameAuthoring> Frames;
    Frames.Reserve(Count);
    const FVector Up = FVector::UpVector;
    for (int32 Frame = 0; Frame < Count; ++Frame)
    {
        const double From = static_cast<double>(Frame) / kSimTickRate;
        const double To = FMath::Min(Length, static_cast<double>(Frame + 1) / kSimTickRate);
        const FTransform Motion = Sequence.ExtractRootMotionFromRange(From, To, FAnimExtractContext(From, true));
        if (Motion.ContainsNaN())
        {
            return false;
        }
        const FFixedVec3 Position = FFixedVec3::FromFVector(Motion.GetTranslation().RotateAngleAxis(MoveAsset->RootMotionYawOffset, Up));
        const FFixed32 Yaw = FFixed32::FromFloat(static_cast<float>(Motion.Rotator().Yaw));
        Frames.Add({FIntVector(Position.X.GetRawValue(), Position.Y.GetRawValue(), Position.Z.GetRawValue()), Yaw.GetRawValue()});
    }
    MoveAsset->Modify();
    MoveAsset->BakedRootMotionDeltas = MoveTemp(Frames);
    MoveAsset->MarkPackageDirty();
    return true;
#else
    return false;
#endif
}

int32 UFighterAnimBaker::BakeEntireMoveset(UFighterMovesetDataAsset* Moveset)
{
    int32 Baked = 0;
    if (Moveset)
    {
        for (UMoveDataAsset* Move : Moveset->Moves)
        {
            Baked += BakeMoveRootMotion(Move);
        }
    }
    return Baked;
}
