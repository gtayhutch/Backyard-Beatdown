#pragma once

#include "GameFramework/Pawn.h"
#include "FightingCharacterPawn.generated.h"

class AFightingMatchManager;
class UFighterAnimSetDataAsset;
class UFightingAnimInstance;
class USkeletalMeshComponent;
struct FFighterSimState;

UCLASS(Blueprintable)
class BACKYARDBEATDOWN_API AFightingCharacterPawn : public APawn
{
    GENERATED_BODY()

public:
    AFightingCharacterPawn();
    void Tick(float DeltaSeconds) override;
    void SyncFromSimulation(const FFighterSimState& PrevState, const FFighterSimState& CurrState, float RenderAlpha);
    void RefreshFromMatch();
    UFightingAnimInstance* GetFightingAnimInstance() const;
    void SetVisualHitOffset(const FVector& Offset);

    UPROPERTY(EditAnywhere, Category="Fighting", meta=(ClampMin="0", ClampMax="1"))
    int32 FighterIndex = 0;

    UPROPERTY(EditInstanceOnly, Category="Fighting")
    TWeakObjectPtr<AFightingMatchManager> MatchManager;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Fighting")
    TObjectPtr<USkeletalMeshComponent> MeshComp;

    UPROPERTY(EditAnywhere, Category="Fighting")
    TObjectPtr<UFighterAnimSetDataAsset> AnimSet;

    UPROPERTY(EditAnywhere, Category="Fighting|Presentation")
    TSubclassOf<AActor> ModularVisualClass;

protected:
    void BeginPlay() override;

private:
    void BindModularVisual();
    uint32 LastVisualResetSerial = 0;
    bool bHasVisualSample = false;
    FVector MeshRestLocation = FVector::ZeroVector;
};
