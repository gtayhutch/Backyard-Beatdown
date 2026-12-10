#pragma once

#include "Components/ActorComponent.h"
#include "SimDebugRenderer.generated.h"

class AFightingMatchManager;

UCLASS()
class BACKYARDBEATDOWN_API USimDebugRenderer : public UActorComponent
{
    GENERATED_BODY()

public:
    void Draw(const AFightingMatchManager& Match) const;

private:
    void DrawCombat(const AFightingMatchManager& Match) const;
    void DrawStage(const AFightingMatchManager& Match) const;
};
