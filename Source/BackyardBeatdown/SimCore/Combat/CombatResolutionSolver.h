#pragma once

#include "../Types/SimCollisionTypes.h"

struct FBakedMove;
struct FBakedMoveset;
struct FBakedStage;
struct FCombatAxisFrame;
struct FFighterSimState;
struct FMatchStateSnapshot;

enum class EHitOutcome : uint8 { None, Hit, Blocked, CounterHit, PowerCrushAbsorbed };

struct FResolvedHitResult
{
    FHitEvent Hit{};
    EHitOutcome Outcome = EHitOutcome::None;
    int32 Damage = 0;
    int32 StunFrames = 0;
    int32 FrameAdvantage = 0;
    int32 ScalePercent = 100;
    bool bTornado = false;
    bool bWallSplat = false;
};

struct FResolvedFrameHits
{
    int32 Count = 0;
    FResolvedHitResult Hits[FFrameHits::Capacity]{};
};

struct FCombatResolutionSolver
{
    static bool IsArmored(const FFighterSimState& Fighter, const FBakedMove* Move);
    static bool TryWallSplat(FMatchStateSnapshot& State, int32 FighterIndex, const FBakedStage& Stage,
        const FFixedVec2& Knockback, FFixed32 PushRadius, bool bCanBreakWall);
    static FResolvedFrameHits ResolveHits(FMatchStateSnapshot& State, const FFrameHits& Contacts,
        const FBakedMoveset (&Movesets)[2], const FBakedStage& Stage, const FCombatAxisFrame (&Axes)[2], FFixed32 PushRadius);
};
