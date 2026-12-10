#include "ComboEngine.h"

#include "../Types/SimTypes.h"
#include "FighterStateMachine.h"
#include "Math/UnrealMathUtility.h"

int32 FComboEngine::GetScalePercent(int32 HitIndex)
{
    constexpr int32 Scale[]{100, 70, 50, 40, 30};
    return Scale[FMath::Clamp(HitIndex, 1, 5) - 1];
}

int32 FComboEngine::GetWallScalePercent(int32 HitIndex)
{
    constexpr int32 Scale[]{60, 50, 40};
    return Scale[FMath::Clamp(HitIndex, 1, 3) - 1];
}

void FComboEngine::TickBeforeMovement(FFighterSimState& Fighter)
{
    if (Fighter.CurrentState == EFighterState::TornadoSpin && Fighter.ComboState.TornadoFrames > 0 &&
        --Fighter.ComboState.TornadoFrames == 0)
    {
        Fighter.CurrentState = EFighterState::AirborneLaunch;
        Fighter.StateFrame = 0;
    }
    if (Fighter.CurrentState == EFighterState::AirborneLaunch || Fighter.CurrentState == EFighterState::TornadoSpin)
    {
        Fighter.Velocity.Z -= FFixed32::FromRaw(Fighter.ComboState.JuggleGravityAccumulator);
    }
    Fighter.Position.SetXY(Fighter.Position.GetXY() + Fighter.HitPushVelocity + Fighter.WakeupVelocity);
    Fighter.HitPushVelocity = Fighter.HitPushVelocity * FFixed32::FromRaw(740);
}

void FComboEngine::FinishMovement(FFighterSimState& Fighter, FFixed32 FloorZ)
{
    if (Fighter.CurrentState == EFighterState::WallSplat && Fighter.StunRemainingFrames == 0)
    {
        Fighter.CurrentState = EFighterState::Grounded;
        Fighter.SpatialMove = ESpatialMove::Neutral;
        Fighter.Position.Z = FloorZ;
        Fighter.StateFrame = 0;
    }
    switch (Fighter.CurrentState)
    {
    case EFighterState::Idle:
    case EFighterState::BlockstunHighMid:
    case EFighterState::BlockstunLow:
    case EFighterState::Grounded:
        Fighter.ComboState = {};
        break;
    default:
        break;
    }
}

void FComboEngine::Refloat(FFighterSimState& Fighter, const FFixedVec2& Direction, bool bTornado)
{
    FComboState& Combo = Fighter.ComboState;
    const int32 Decay = FMath::Clamp(Combo.HitCount, 1, 10);
    Combo.JuggleGravityAccumulator = (Decay - 1) * 18;
    FFixedVec3 Velocity;
    Velocity.SetXY(Direction * FFixed32::FromRaw(bTornado ? 1200 : 1300 + Decay * 390));
    Velocity.Z = FFixed32::FromRaw(bTornado ? 9500 : FMath::Max(700, 6000 - Decay * 650));
    FFighterStateMachine::EnterLaunch(Fighter, Velocity);
    if (bTornado)
    {
        Combo.bUsedTornado = true;
        Combo.TornadoFrames = 38;
        Fighter.CurrentState = EFighterState::TornadoSpin;
    }
}
