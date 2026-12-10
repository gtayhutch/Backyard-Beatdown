#pragma once

#include "Engine/DataAsset.h"
#include "../SimCore/Spatial/StageWallTypes.h"
#include "StageDataAsset.generated.h"

struct FBakedStage;

USTRUCT(BlueprintType)
struct FStageWallAuthoring
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category="Stage")
    FVector2D Start = FVector2D::ZeroVector;

    UPROPERTY(EditAnywhere, Category="Stage")
    FVector2D End = FVector2D::ZeroVector;

    UPROPERTY(EditAnywhere, Category="Stage")
    EWallProperty Property = EWallProperty::Standard;
};

UCLASS(BlueprintType)
class BACKYARDBEATDOWN_API UStageDataAsset : public UPrimaryDataAsset
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere, Category="Stage")
    bool bIsInfiniteStage = false;

    UPROPERTY(EditAnywhere, Category="Stage")
    float FloorZ = 0.0f;

    UPROPERTY(EditAnywhere, Category="Stage")
    bool bHasBreakableFloor = false;

    UPROPERTY(EditAnywhere, Category="Stage", meta=(EditCondition="!bIsInfiniteStage"))
    TArray<FVector2D> PolygonVertices;

    UPROPERTY(EditAnywhere, Category="Stage", meta=(EditCondition="!bIsInfiniteStage"))
    TArray<EWallProperty> SegmentProperties;

    UPROPERTY(EditAnywhere, Category="Stage")
    FVector2D P1SpawnXY = FVector2D(-150.0, 0.0);

    UPROPERTY(EditAnywhere, Category="Stage")
    FVector2D P2SpawnXY = FVector2D(150.0, 0.0);

    UPROPERTY(EditAnywhere, Category="Stage")
    TObjectPtr<UStageDataAsset> NextStageAfterBreak;

    bool Bake(FBakedStage& OutStage) const;
};
