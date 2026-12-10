#include "SimTypes.h"

uint32 ComputeSnapshotChecksum(const FMatchStateSnapshot& Snapshot)
{
    uint32 Hash = 2166136261u;
    const uint8* Bytes = reinterpret_cast<const uint8*>(&Snapshot);
    for (SIZE_T I = 0; I < sizeof(Snapshot); ++I)
    {
        Hash ^= Bytes[I];
        Hash *= 16777619u;
    }
    return Hash;
}

FFightingSimulation::FFightingSimulation()
{
    InitializeStage(FBakedStage{});
}

void FFightingSimulation::InitializeStage(const FBakedStage& InStage)
{
    Stage = InStage;
    MovementConfig.FloorZ = Stage.FloorZ;
    CurrentSnapshot = FMatchStateSnapshot{};
    for (int32 Index = 0; Index < 2; ++Index)
    {
        FFighterSimState& Fighter = CurrentSnapshot.Fighters[Index];
        Fighter.Position.SetXY(Stage.SpawnXY[Index]);
        Fighter.Position.Z = Stage.FloorZ;
    }
    FCombatAxisFrame Axes[2];
    FCombatAxisSolver::UpdateAxes(CurrentSnapshot, Axes);
}

void FFightingSimulation::StepSimulation(const FFrameInputPair& Inputs, bool /*bIsResimulating*/, bool bTestMotion)
{
    constexpr int32 MaxFrame = std::numeric_limits<int32>::max();
    if (CurrentSnapshot.SimFrame == MaxFrame)
    {
        return;
    }
    ++CurrentSnapshot.SimFrame;
    if (CurrentSnapshot.MatchTimerFrames > 0)
    {
        --CurrentSnapshot.MatchTimerFrames;
    }

    for (int32 Index = 0; Index < 2; ++Index)
    {
        FFighterSimState& Fighter = CurrentSnapshot.Fighters[Index];
        if (Fighter.StateFrame < MaxFrame)
        {
            ++Fighter.StateFrame;
        }
        if (bTestMotion)
        {
            const int32 Direction = (Inputs.PlayerInput[Index] & 1u) != 0 ? 1 : -1;
            const int32 Degrees = (CurrentSnapshot.SimFrame % 360 + Index * 90) % 360;
            const int32 Drift = static_cast<int32>(CurrentSnapshot.RngState.Next() % 9u) - 4;
            Fighter.Velocity.X = FFixed32::FromInt(60 * Direction + Drift);
            Fighter.Velocity.Y = FFixed32::FromInt(40) * FFixedTrig::Sin(FFixed32::FromInt(Degrees));
            const FFixed32 FramesPerSecond = FFixed32::FromInt(kSimTickRate);
            Fighter.Position.X += Fighter.Velocity.X / FramesPerSecond;
            Fighter.Position.Y += Fighter.Velocity.Y / FramesPerSecond;
        }
    }

    if (!bTestMotion)
    {
        FCombatAxisFrame Axes[2];
        FCombatAxisSolver::UpdateAxes(CurrentSnapshot, Axes);
        const FFixedVec3 BeforeMovement[2] = {CurrentSnapshot.Fighters[0].Position, CurrentSnapshot.Fighters[1].Position};
        FMovementSolver::StepMovement(CurrentSnapshot, Inputs, Axes, MovementConfig);
        FStageCollisionSolver::ResolveStageBounds(CurrentSnapshot, Stage, MovementConfig.PushRadius);
        FMovementSolver::ResolvePushCylinders(CurrentSnapshot, MovementConfig);
        if (!Stage.bIsInfiniteStage)
        {
            const FFixedVec2 BeforeReclamp[2] = {
                CurrentSnapshot.Fighters[0].Position.GetXY(), CurrentSnapshot.Fighters[1].Position.GetXY()};
            FStageCollisionSolver::ResolveStageBounds(CurrentSnapshot, Stage, MovementConfig.PushRadius);
            FStageCollisionSolver::ResolveWallPushTransfer(CurrentSnapshot, Stage, MovementConfig, BeforeReclamp, BeforeMovement);
        }
        FCombatAxisSolver::UpdateAxes(CurrentSnapshot, Axes);
    }
}

void FFightingSimulation::SaveState(FMatchStateSnapshot& OutSnapshot) const
{
    OutSnapshot = CurrentSnapshot;
}

void FFightingSimulation::LoadState(const FMatchStateSnapshot& InSnapshot)
{
    CurrentSnapshot = InSnapshot;
}
