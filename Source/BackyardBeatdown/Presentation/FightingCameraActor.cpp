#include "FightingCameraActor.h"

#include "FightingMatchManager.h"
#include "Camera/CameraComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

AFightingCameraActor::AFightingCameraActor()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;
    GetCameraComponent()->SetProjectionMode(ECameraProjectionMode::Perspective);
    GetCameraComponent()->SetConstraintAspectRatio(false);
}

void AFightingCameraActor::BeginPlay()
{
    Super::BeginPlay();
    if (!MatchManager.IsValid())
    {
        TActorIterator<AFightingMatchManager> Match(GetWorld());
        if (Match) { MatchManager = *Match; }
    }
    if (AFightingMatchManager* Match = MatchManager.Get())
    {
        AddTickPrerequisiteActor(Match);
        Tick(0.0f);
        if (APlayerController* Player = GetWorld()->GetFirstPlayerController())
        {
            Player->SetViewTarget(this);
        }
    }
}

void AFightingCameraActor::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const AFightingMatchManager* Match = MatchManager.Get();
    if (!Match)
    {
        return;
    }
    if (Match->GetVisualResetSerial() != LastVisualResetSerial)
    {
        LastVisualResetSerial = Match->GetVisualResetSerial();
        bHasFrame = false;
    }

    const FMatchStateSnapshot& Current = Match->GetCurrentSnapshot();
    const FMatchStateSnapshot& Previous = Match->GetPreviousSnapshot();
    const auto Position = [&](int32 Index)
    {
        const FVector From = Previous.Fighters[Index].Position.ToFVector();
        const FVector To = Current.Fighters[Index].Position.ToFVector();
        return FVector::DistSquared(From, To) > FMath::Square(150.0) ? To :
            FMath::Lerp(From, To, Match->GetRenderAlpha());
    };
    const FVector A = Position(0);
    const FVector B = Position(1);
    const double Separation = FVector::Dist2D(A, B);
    const double HeightDelta = FMath::Abs(A.Z - B.Z);
    FVector TargetFocus = (A + B) * 0.5;
    TargetFocus.Z = 0.35 * FMath::Max(A.Z, B.Z) + 0.65 * FMath::Min(A.Z, B.Z) + BaseFocusHeight;
    const double TargetDistance = FMath::Clamp(BaseDistance + Separation * DistanceScale + HeightDelta * HeightZoomScale,
        static_cast<double>(MinDistance), static_cast<double>(FMath::Max(MinDistance, MaxDistance)));
    const float TargetFOV = static_cast<float>(48.0 + FMath::Clamp(Separation / 540.0 + HeightDelta / 260.0, 0.0, 1.0) * 10.0);
    const FFixedVec2 ViewRight = Current.CameraRightAxis;
    const FVector TargetNormal(-ViewRight.Y.ToFloat(), ViewRight.X.ToFloat(), 0.0);
    const float OrbitWeight = bHasFrame ? 1.0f - FMath::Exp(-OrbitInterpSpeed * DeltaSeconds) : 1.0f;
    const float FrameWeight = bHasFrame ? 1.0f - FMath::Exp(-FramingInterpSpeed * DeltaSeconds) : 1.0f;
    const double Yaw = OrbitNormal.Rotation().Yaw + OrbitWeight *
        FMath::FindDeltaAngleDegrees(OrbitNormal.Rotation().Yaw, TargetNormal.Rotation().Yaw);
    OrbitNormal = FRotator(0.0, Yaw, 0.0).Vector();
    FocusPoint = FMath::Lerp(FocusPoint, TargetFocus, FrameWeight);
    BoomDistance = FMath::Lerp(BoomDistance, TargetDistance, FrameWeight);
    BaseFOV = FMath::Lerp(BaseFOV, TargetFOV, FrameWeight);
    bHasFrame = true;

    const FBakedStage& Stage = Match->GetBakedStage();
    const auto InsideStage = [&Stage, &Current, this](const FVector& Location)
    {
        const FFixedVec2 XY = FFixedVec3::FromFVector(Location).GetXY();
        const FFixedVec2 Safe = FStageCollisionSolver::ClampPositionXY(Stage, XY,
            FFixed32::FromFloat(WallMargin), Current.BrokenWallMask);
        return FVector(Safe.X.ToFloat(), Safe.Y.ToFloat(), Location.Z);
    };
    const FVector Desired = FocusPoint + OrbitNormal * BoomDistance + FVector(0.0, 0.0, BaseCameraHeight);
    FVector Location = InsideStage(Desired);
    Location.Z += FMath::Clamp(FVector::Dist2D(Location, Desired) * 0.20, 0.0, 45.0);
    const FRotator View = (FocusPoint - Location).Rotation();
    if (!PendingLocationOffset.IsNearlyZero())
    {
        Location = InsideStage(Location + View.RotateVector(PendingLocationOffset));
    }
    // A nearby wall can shorten the boom below the distance used to choose the base FOV.
    // Account for the vertical frame and the actual camera depth before applying impact offsets.
    double FramingTangent = 0.0;
    for (const FVector& Fighter : {A, B})
    {
        for (const double Height : {25.0, 165.0})
        {
            const FVector InView = View.UnrotateVector(Fighter + FVector(0.0, 0.0, Height) - Location);
            const double Depth = FMath::Max(1.0, InView.X);
            const double Required = FMath::Max((FMath::Abs(InView.Y) + 32.0) / Depth,
                FMath::Abs(InView.Z) * (16.0 / 9.0) / Depth);
            FramingTangent = FMath::Max(FramingTangent, Required);
        }
    }
    const float SafeFOV = static_cast<float>(FMath::RadiansToDegrees(2.0 * FMath::Atan(1.03 * FramingTangent)));
    const float FramingFOV = FMath::Clamp(FMath::Max(BaseFOV, SafeFOV), 30.0f, 85.0f);
    SetActorLocationAndRotation(Location, View + PendingRotationOffset);
    GetCameraComponent()->SetFieldOfView(FMath::Clamp(FramingFOV + PendingFOVOffset, 30.0f, 90.0f));
    const float Decay = FMath::Exp(-28.0f * DeltaSeconds);
    PendingLocationOffset *= Decay;
    PendingRotationOffset = PendingRotationOffset * Decay;
    PendingFOVOffset *= Decay;
}

void AFightingCameraActor::AddCameraOffset(const FVector& LocalOffset, const FRotator& RotationOffset, float FOVOffset)
{
    PendingLocationOffset += LocalOffset;
    PendingRotationOffset += RotationOffset;
    PendingFOVOffset += FOVOffset;
}

void AFightingCameraActor::ClearCameraOffsets()
{
    PendingLocationOffset = FVector::ZeroVector;
    PendingRotationOffset = FRotator::ZeroRotator;
    PendingFOVOffset = 0.0f;
}
