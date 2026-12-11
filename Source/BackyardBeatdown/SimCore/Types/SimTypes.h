#pragma once

#include "../Spatial/StageCollisionSolver.h"
#include "../Input/InputBuffer.h"
#include "../Combat/BakedMoveset.h"
#include "../Combat/FighterStateTypes.h"
#include "../Combat/ComboEngine.h"
#include "../Combat/CombatResolutionSolver.h"
#include "../Combat/MatchFlowSolver.h"

#include <type_traits>

inline constexpr int32 kSimTickRate = 60;

struct FFrameInputPair
{
    uint16 PlayerInput[2] = {};
    bool bScreenRelative = false;
};

struct FFighterSimState
{
    FFixedVec3 Position{};
    FFixedVec3 Velocity{};
    FFixed32 FacingYaw{};
    int32 Health = 180;
    int32 MaxHealth = 180;
    EFighterState CurrentState = EFighterState::Idle;
    uint8 Reserved[3] = {};
    int32 StateFrame = 0;
    int32 MoveTimer = 0;
    FFixedVec2 SavedForwardAxis{};
    FFixed32 OrbitRadius{};
    uint16 PreviousMovementInput = 0;
    ESpatialMove SpatialMove = ESpatialMove::Neutral;
    int8 OrbitSign = 0;
    bool bLockFacingYaw = false;
    uint8 MovementReserved[3] = {};
    FInputRingBuffer InputBuffer{};
    int32 ActiveMoveID = -1;
    int32 QueuedStringMoveID = -1;
    int32 QueuedStringExecuteFrame = -1;
    int32 ActiveStanceID = 0;
    int32 StunRemainingFrames = 0;
    int32 WhileStandingTimer = 0;
    int32 ForwardRunFrames = 0;
    uint32 LandedHitIDMask = 0;
    bool bIsBackturned = false;
    uint8 FighterStateReserved[3] = {};
    int32 RecoverableHealth = 0;
    FFixedVec2 HitPushVelocity{};
    FComboState ComboState{};
    int32 ActiveThrowID = -1;
    EGroundedOrientation GroundOrientation = EGroundedOrientation::FaceUpFeetToward;
    EWakeupOption ActiveWakeupOption = EWakeupOption::None;
    bool bIsInvulnerableToStrikes = false;
    bool bIsInvulnerableToThrows = false;
    bool bImpactTechWindow = false;
    uint8 GroundReserved[3] = {};
    int32 GroundImpactTimer = 0;
    int32 ConsecutiveOTGHits = 0;
    int32 HitstopFrames = 0;
    FFixedVec2 WakeupVelocity{};
    int32 HeatFramesRemaining = 0;
    int32 HeatDurationFrames = 0;
    bool bInRage = false;
    bool bCanUseRageArt = false;
    bool bRageArtUsedThisRound = false;
    bool bInHeat = false;
    bool bHeatUsedThisRound = false;
    bool bUsingRageArt = false;
    uint8 HeatDashFrames = 0;
    bool bHeatChordHeld = false;
    bool bHeatChordConsumed = false;
    bool bSuppressNeutralGuard = false;
    uint8 ResourceReserved[2]{};
    int32 TrainingRecoveryFrames = 0;
};

struct FMatchStateSnapshot
{
    int32 SimFrame = 0;
    int32 MatchTimerFrames = 60 * kSimTickRate;
    FFighterSimState Fighters[2] = {};
    FSimRng RngState{};
    uint16 BrokenWallMask = 0;
    uint8 FloorBreakCount = 0;
    uint8 ActiveStageZone = 0;
    FFixedVec2 CameraRightAxis{FFixed32::FromInt(1), {}};
    FThrowLockState ThrowLock{};
    int32 GlobalHitstopFrames = 0;
    FMatchFlowState MatchFlow{};
};

static_assert(std::is_trivially_copyable_v<FMatchStateSnapshot>);
static_assert(std::has_unique_object_representations_v<FMatchStateSnapshot>,
    "Snapshot hashing requires a layout without padding.");

BACKYARDBEATDOWN_API uint32 ComputeSnapshotChecksum(const FMatchStateSnapshot& Snapshot);

class BACKYARDBEATDOWN_API FFightingSimulation
{
public:
    FFightingSimulation();

    void InitializeStage(const FBakedStage& InStage);
    void InitializeMoveset(int32 FighterIndex, FBakedMoveset InMoveset);
    void EnableMatchFlow(bool bTraining = false);
    void SetRoundTimer(int32 Frames);
    void SetTrainingNeutralGuard(bool bAllowed) { CurrentSnapshot.Fighters[1].bSuppressNeutralGuard = !bAllowed; }
    void StepSimulation(const FFrameInputPair& Inputs, bool bIsResimulating, bool bTestMotion = false);
    void SaveState(FMatchStateSnapshot& OutSnapshot) const;
    void LoadState(const FMatchStateSnapshot& InSnapshot);
    const FMatchStateSnapshot& GetCurrentSnapshot() const { return CurrentSnapshot; }
    const FMovementConfig& GetMovementConfig() const { return MovementConfig; }
    const FBakedStage& GetStage() const { return Stage; }
    const FBakedMoveset& GetMoveset(int32 FighterIndex) const
    {
        check(FighterIndex >= 0 && FighterIndex < 2);
        return Movesets[FMath::Clamp(FighterIndex, 0, 1)];
    }
    const FFrameHits& GetFrameHits() const { return FrameHits; }
    const FResolvedFrameHits& GetResolvedHits() const { return ResolvedHits; }
    bool TryTriggerWallBreak(int32 SegmentIndex) { return FStageCollisionSolver::TryTriggerWallBreak(CurrentSnapshot, Stage, SegmentIndex); }

private:
    FMatchStateSnapshot CurrentSnapshot{};
    FMovementConfig MovementConfig{};
    FBakedStage Stage{};
    FBakedMoveset Movesets[2];
    FFrameHits FrameHits{};
    FResolvedFrameHits ResolvedHits{};
};
