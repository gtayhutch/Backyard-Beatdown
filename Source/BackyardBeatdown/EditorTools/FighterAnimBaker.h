#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "FighterAnimBaker.generated.h"

class UMoveDataAsset;
class UFighterMovesetDataAsset;

UCLASS()
class BACKYARDBEATDOWN_API UFighterAnimBaker : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()

public:
    UFUNCTION(BlueprintCallable, CallInEditor, Category="Fighting|Animation")
    static bool BakeMoveRootMotion(UMoveDataAsset* MoveAsset);

    UFUNCTION(BlueprintCallable, CallInEditor, Category="Fighting|Animation")
    static int32 BakeEntireMoveset(UFighterMovesetDataAsset* Moveset);
};
