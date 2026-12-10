#pragma once

#include "CoreTypes.h"
#include "UObject/ObjectMacros.h"
#include "FighterStateTypes.generated.h"

UENUM(BlueprintType)
enum class EFighterState : uint8
{
    Idle, WalkForward, WalkBackward, CrouchTransition, FullCrouch, WhileStandingWindow,
    DashForward, WhileRunning, Backdash, SidestepLeft, SidestepRight, SidewalkLeft, SidewalkRight, Jump,
    AttackStartup, AttackActive, AttackRecovery, Stance,
    BlockstunHighMid, BlockstunLow, Hitstun, CounterHitStun, AirborneLaunch, TornadoSpin, WallSplat, Grounded, Wakeup,
    ThrowStartup, ThrowLocked, ThrowBreak
};

constexpr bool IsAttacking(EFighterState State)
{
    return State == EFighterState::AttackStartup || State == EFighterState::AttackActive || State == EFighterState::AttackRecovery;
}

constexpr bool IsGrounded(EFighterState State) { return State == EFighterState::Grounded; }

constexpr bool IsAirborne(EFighterState State)
{
    return State == EFighterState::Jump || State == EFighterState::AirborneLaunch || State == EFighterState::TornadoSpin;
}

constexpr bool IsActionable(EFighterState State)
{
    return (State <= EFighterState::SidewalkRight && State != EFighterState::Backdash) || State == EFighterState::Stance;
}

constexpr bool CanAutoFace(EFighterState State)
{
    return State <= EFighterState::Backdash || State == EFighterState::SidewalkLeft ||
        State == EFighterState::SidewalkRight || State == EFighterState::Stance;
}
