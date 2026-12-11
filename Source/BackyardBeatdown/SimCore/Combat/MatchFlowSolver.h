#pragma once

#include "CoreTypes.h"
#include "../Math/FixedMath.h"

struct FBakedStage;
struct FFighterSimState;
struct FMatchStateSnapshot;

enum class EMatchPhase : uint8 { RoundIntro, ActiveCombat, KOSlowMo, RoundOver, MatchOver };
enum class ERoundFinish : uint8 { None, Knockout, DoubleKnockout, TimeOver, Perfect };

struct FMatchFlowState
{
    int32 PhaseFrame = 0;
    int32 RoundNumber = 1;
    int32 RoundsToWin = 3;
    int32 RoundWins[2]{};
    int32 RoundTimerFrames = 3600;
    int32 LastRoundWinner = -1;
    EMatchPhase Phase = EMatchPhase::RoundIntro;
    ERoundFinish Finish = ERoundFinish::None;
    bool bEnabled = false;
    bool bTraining = false;
};

struct BACKYARDBEATDOWN_API FMatchFlowSolver
{
    static constexpr int32 HeatBurstFrames = 600;
    static constexpr int32 HeatEngagerFrames = 900;

    static void StartRound(FMatchStateSnapshot& State, const FBakedStage& Stage);
    static bool BeginFrame(FMatchStateSnapshot& State, const FBakedStage& Stage, uint8 FrozenMask);
    static void FinishFrame(FMatchStateSnapshot& State, uint8 FrozenMask, FFixed32 FloorZ = FFixed32{});
    static void UpdateRage(FFighterSimState& Fighter);
    static bool TryActivateHeat(FFighterSimState& Fighter, int32 Frames);
};
