#pragma once

#include "CombatAxisSolver.h"

struct FFrameInputPair;
struct FBakedMoveset;

// Temporary input bits until the command pipeline is added.
enum class EMovementInput : uint16
{
    Forward = 1 << 0,
    Back = 1 << 1,
    Left = 1 << 2,
    Right = 1 << 3,
    DashForward = 1 << 4,
    Backdash = 1 << 5,
    Crouch = 1 << 6,
    Jump = 1 << 7
};

enum class ESpatialMove : uint8
{
    Neutral, Walk, DashForward, Running, Backdash, Sidestep, Sidewalk, Crouch, Jump, Landing
};

struct FMovementConfig
{
    FFixed32 WalkForwardSpeed = FFixed32::FromRaw(3500);
    FFixed32 WalkBackSpeed = FFixed32::FromRaw(2800);
    FFixed32 DashPeakSpeed = FFixed32::FromInt(8);
    FFixed32 RunSpeed = FFixed32::FromInt(6);
    FFixed32 BackdashPeakSpeed = FFixed32::FromInt(7);
    FFixed32 BackdashEndSpeed = FFixed32::FromInt(1);
    FFixed32 SidestepSpeed = FFixed32::FromRaw(4400);
    FFixed32 SidewalkSpeed = FFixed32::FromInt(3);
    FFixed32 JumpZVelocity = FFixed32::FromRaw(11800);
    FFixed32 GravityZ = FFixed32::FromRaw(320);
    FFixed32 FloorZ{};
    FFixed32 PushRadius = FFixed32::FromInt(38);
    FFixed32 PushHeight = FFixed32::FromInt(175);
    int32 DashFrames = 12;
    int32 BackdashFrames = 14;
    int32 BackdashCancelFrame = 4;
    int32 SidestepFrames = 14;
};

struct FMovementSolver
{
    static void StepMovement(FMatchStateSnapshot& State, const FFrameInputPair& Inputs,
        const FCombatAxisFrame (&Axes)[2], const FMovementConfig& Config, uint8 FrozenMask = 0);
    static void ApplyAttackRootMotion(FMatchStateSnapshot& State, const FBakedMoveset (&Movesets)[2], uint8 FrozenMask = 0);
    static FFixed32 GetPushOverlap(const FMatchStateSnapshot& State, const FMovementConfig& Config);
    static void ResolvePushCylinders(FMatchStateSnapshot& State, const FMovementConfig& Config, uint8 FrozenMask = 0);
};
