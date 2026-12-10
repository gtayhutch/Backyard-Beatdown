#pragma once

#include "Engine/DataAsset.h"
#include "../SimCore/Combat/MoveTypes.h"
#include "../SimCore/Combat/GroundStateTypes.h"
#include "../SimCore/Input/SimInputTypes.h"
#include "MoveDataAsset.generated.h"

class UMoveDataAsset;
class UThrowDataAsset;
class UAnimSequence;

USTRUCT(BlueprintType)
struct FRootMotionFrameAuthoring
{
    GENERATED_BODY()

    UPROPERTY(VisibleAnywhere, Category="Root Motion")
    FIntVector DeltaPositionRaw = FIntVector::ZeroValue;

    UPROPERTY(VisibleAnywhere, Category="Root Motion")
    int32 DeltaYawRaw = 0;
};

USTRUCT(BlueprintType)
struct FHitboxAuthoring
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category="Collision")
    int32 ActiveStartFrame = 0;

    UPROPERTY(EditAnywhere, Category="Collision")
    int32 ActiveEndFrame = 0;

    UPROPERTY(EditAnywhere, Category="Collision")
    uint8 HitID = 0;

    UPROPERTY(EditAnywhere, Category="Collision")
    FVector Start = FVector::ZeroVector;

    UPROPERTY(EditAnywhere, Category="Collision")
    FVector End = FVector::ZeroVector;

    UPROPERTY(EditAnywhere, Category="Collision")
    float Radius = 14.0f;
};

USTRUCT(BlueprintType)
struct FStringBranchAuthoring
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category="String")
    TObjectPtr<UMoveDataAsset> TargetMove;

    UPROPERTY(EditAnywhere, Category="String")
    uint8 RequiredDirection = 0;

    UPROPERTY(EditAnywhere, Category="String")
    uint8 RequiredButtonMask = 0;

    UPROPERTY(EditAnywhere, Category="String")
    int32 BufferWindowStartFrame = 0;

    UPROPERTY(EditAnywhere, Category="String")
    int32 BufferWindowEndFrame = 0;

    UPROPERTY(EditAnywhere, Category="String")
    int32 BranchExecuteFrame = 0;
};

UCLASS(BlueprintType)
class BACKYARDBEATDOWN_API UMoveDataAsset : public UPrimaryDataAsset
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere, Category="Command")
    FName MoveTag;

    UPROPERTY(EditAnywhere, Category="Animation")
    TObjectPtr<UAnimSequence> AnimSequence;

    UPROPERTY(EditAnywhere, Category="Animation")
    float RootMotionYawOffset = 0.0f;

    UPROPERTY(VisibleAnywhere, Category="Animation")
    TArray<FRootMotionFrameAuthoring> BakedRootMotionDeltas;

    UPROPERTY(EditAnywhere, Category="Command")
    uint8 RequiredDirection = 0;

    UPROPERTY(EditAnywhere, Category="Command")
    uint8 RequiredButtonMask = 1;

    UPROPERTY(EditAnywhere, Category="Command")
    EMotionType RequiredMotion = EMotionType::None;

    UPROPERTY(EditAnywhere, Category="Command")
    uint16 AllowedEntryContexts = EntryContextBit(EEntryContext::Standing);

    UPROPERTY(EditAnywhere, Category="Command")
    int32 RequiredStanceID = 0;

    UPROPERTY(EditAnywhere, Category="Timing")
    int32 StartupFrames = 10;

    UPROPERTY(EditAnywhere, Category="Timing")
    int32 ActiveFrames = 2;

    UPROPERTY(EditAnywhere, Category="Timing")
    int32 RecoveryFrames = 18;

    UPROPERTY(EditAnywhere, Category="Timing")
    int32 HitAdvantage = 0;

    UPROPERTY(EditAnywhere, Category="Timing")
    int32 BlockAdvantage = 0;

    UPROPERTY(EditAnywhere, Category="Timing")
    int32 CounterHitAdvantage = 0;

    UPROPERTY(EditAnywhere, Category="Timing")
    int32 HitstopFrames = 8;

    UPROPERTY(EditAnywhere, Category="Combat")
    EHitLevel HitLevel = EHitLevel::High;

    UPROPERTY(EditAnywhere, Category="Combat")
    ETrackingType TrackingType = ETrackingType::Linear;

    UPROPERTY(EditAnywhere, Category="Combat")
    ECrushProperty CrushProperty = ECrushProperty::None;

    UPROPERTY(EditAnywhere, Category="Combat")
    int32 CrushStartFrame = 0;

    UPROPERTY(EditAnywhere, Category="Combat")
    int32 CrushEndFrame = 0;

    UPROPERTY(EditAnywhere, Category="Combat")
    int32 Damage = 12;

    UPROPERTY(EditAnywhere, Category="Combat")
    int32 ChipDamage = 0;

    UPROPERTY(EditAnywhere, Category="Armor")
    bool bIsPowerCrush = false;

    UPROPERTY(EditAnywhere, Category="Combat")
    bool bBreaksNeutralGuard = false;

    UPROPERTY(EditAnywhere, Category="Combat")
    bool bBreaksWalls = false;

    UPROPERTY(EditAnywhere, Category="Ground")
    EWakeupOption WakeupOption = EWakeupOption::None;

    UPROPERTY(EditAnywhere, Category="Ground")
    bool bKnocksDownOnCH = false;

    UPROPERTY(EditAnywhere, Category="Ground")
    bool bGroundFlips = false;

    UPROPERTY(EditAnywhere, Category="Armor")
    int32 ArmorStartFrame = 0;

    UPROPERTY(EditAnywhere, Category="Armor")
    int32 ArmorEndFrame = 0;

    UPROPERTY(EditAnywhere, Category="Combat")
    bool bIsTornado = false;

    UPROPERTY(EditAnywhere, Category="Combat")
    bool bIsWallSplat = false;

    UPROPERTY(EditAnywhere, Category="Combat")
    bool bHitsGrounded = false;

    UPROPERTY(EditAnywhere, Category="Combat")
    bool bIsHeatEngager = false;

    UPROPERTY(EditAnywhere, Category="Combat")
    bool bLaunchesOnHit = false;

    UPROPERTY(EditAnywhere, Category="Combat")
    bool bLaunchesOnCH = false;

    UPROPERTY(EditAnywhere, Category="Transition")
    int32 ExitToStanceID = 0;

    UPROPERTY(EditAnywhere, Category="Transition")
    bool bEndsInFullCrouch = false;

    UPROPERTY(EditAnywhere, Category="Combat")
    FVector LaunchVelocity = FVector::ZeroVector;

    UPROPERTY(EditAnywhere, Category="Combat")
    FVector CHLaunchVelocity = FVector::ZeroVector;

    UPROPERTY(EditAnywhere, Category="String")
    TArray<FStringBranchAuthoring> StringBranches;

    UPROPERTY(EditAnywhere, Category="Collision")
    TArray<FHitboxAuthoring> Hitboxes;
};

UCLASS(BlueprintType)
class BACKYARDBEATDOWN_API UFighterMovesetDataAsset : public UPrimaryDataAsset
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere, Category="Moveset")
    TArray<TObjectPtr<UMoveDataAsset>> Moves;

    UPROPERTY(EditAnywhere, Category="Moveset")
    TArray<TObjectPtr<UThrowDataAsset>> Throws;
};
