#pragma once

#include "Components/ActorComponent.h"
#include "FighterInputBridge.generated.h"

class APlayerController;
class UInputAction;
class UInputMappingContext;
class UEnhancedInputComponent;
struct FFrameInputPair;

UCLASS(ClassGroup=(Input), meta=(BlueprintSpawnableComponent))
class BACKYARDBEATDOWN_API UFighterInputBridge : public UActorComponent
{
    GENERATED_BODY()

public:
    bool Install(APlayerController& Controller);
    FFrameInputPair ReadInput() const;
    const UInputAction* GetAction(int32 FighterIndex, int32 ActionIndex) const;

protected:
    void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    static constexpr int32 ActionsPerFighter = 8;
    static constexpr int32 FighterCount = 2;

    UPROPERTY(Transient)
    TObjectPtr<APlayerController> InputController;

    UPROPERTY(Transient)
    TObjectPtr<UEnhancedInputComponent> ValueBindings;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UInputMappingContext>> Contexts;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UInputAction>> Actions;
};
