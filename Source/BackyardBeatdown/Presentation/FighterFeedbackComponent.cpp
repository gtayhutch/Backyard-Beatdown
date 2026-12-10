#include "FighterFeedbackComponent.h"

#include "FightingCameraActor.h"
#include "FightingCharacterPawn.h"
#include "../SimCore/Types/SimTypes.h"
#include "DrawDebugHelpers.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

AFightingCameraActor* UFighterFeedbackComponent::FindCamera()
{
    if (!Camera.IsValid())
    {
        TActorIterator<AFightingCameraActor> It(GetWorld());
        if (It) { Camera = *It; }
    }
    return Camera.Get();
}

void UFighterFeedbackComponent::Dispatch(const FHitPresentationEvent& Event)
{
    bool bShake = false;
    bool bPulse = false;
    FColor Color = FColor::White;
    float Pitch = 1.0f;
    switch (Event.Type)
    {
    case EHitPresentationType::NormalHit:
        OnHitConfirmed.Broadcast(Event); Color = FColor(255, 205, 99); bShake = true; break;
    case EHitPresentationType::CounterHit:
        OnCounterHit.Broadcast(Event); Color = FColor(255, 93, 60); Pitch = 0.82f; bShake = bPulse = true; break;
    case EHitPresentationType::Blocked:
        OnAttackBlocked.Broadcast(Event); Color = FColor(102, 188, 255); Pitch = 1.2f; bShake = true; break;
    case EHitPresentationType::PowerCrushAbsorb:
        OnPowerCrushAbsorb.Broadcast(Event); Color = FColor(95, 240, 214); Pitch = 0.92f; bShake = true; break;
    case EHitPresentationType::HomingTrail:
        OnHomingMoveStarted.Broadcast(Event.AttackerIndex, Event.WorldLocation); Color = FColor(225, 99, 255); Pitch = 1.32f; break;
    case EHitPresentationType::Tornado:
        OnTornado.Broadcast(Event); Color = FColor(231, 123, 255); Pitch = 1.15f; bPulse = true; break;
    case EHitPresentationType::WallSplat:
        OnWallSplat.Broadcast(Event); Color = FColor::Orange; Pitch = 0.68f; bPulse = bShake = true; break;
    case EHitPresentationType::WallBreak:
        OnWallBreak.Broadcast(Event); Color = FColor::Orange; Pitch = 0.72f; bPulse = true; break;
    case EHitPresentationType::ThrowConnect:
    case EHitPresentationType::ThrowBreak:
        OnThrowEvent.Broadcast(Event); Color = FColor(182, 255, 112); Pitch = 1.18f; break;
    case EHitPresentationType::WhiffSwing:
        OnWhiffSwing.Broadcast(Event); Color = FColor(183, 187, 196); Pitch = 1.25f; break;
    case EHitPresentationType::RoundKO:
        OnRoundKO.Broadcast(Event); Color = FColor::Red; Pitch = 0.62f; bPulse = true;
        TriggerKOSlowMo(1.2f, 0.25f);
        break;
    }
    if (bShake && Event.DefenderIndex >= 0 && Event.DefenderIndex < 2)
    {
        bShakeFighter[Event.DefenderIndex] = true;
    }
    if (bPulse)
    {
        if (AFightingCameraActor* View = FindCamera())
        {
            View->AddCameraOffset(FVector(0, Event.AttackerIndex == 0 ? 2.0 : -2.0, 1.5), FRotator(-0.35, 0.0, 0.25), -1.8f);
        }
    }
    if (USoundBase* Sound = Sounds.FindRef(Event.Type))
    {
        UGameplayStatics::PlaySoundAtLocation(this, Sound, Event.WorldLocation, 1.0f, Pitch);
    }
    if (bDrawDebugFeedback && Event.Type != EHitPresentationType::WhiffSwing)
    {
        DrawDebugSphere(GetWorld(), Event.WorldLocation, bPulse ? 18.0f : 12.0f, 12, Color, false, 0.18f, 0, 2.0f);
    }
    OnPresented.Broadcast(Event);
}

void UFighterFeedbackComponent::TickPresentation(const FMatchStateSnapshot& State)
{
    if (!Fighters[0].IsValid() || !Fighters[1].IsValid())
    {
        for (TActorIterator<AFightingCharacterPawn> Pawn(GetWorld()); Pawn; ++Pawn)
        {
            if (Pawn->FighterIndex >= 0 && Pawn->FighterIndex < 2)
            {
                Fighters[Pawn->FighterIndex] = *Pawn;
            }
        }
    }
    bShakeDirection = !bShakeDirection;
    for (int32 Index = 0; Index < 2; ++Index)
    {
        const bool bFrozen = State.Fighters[Index].HitstopFrames > 0 || State.GlobalHitstopFrames > 0;
        bShakeFighter[Index] &= bFrozen;
        if (AFightingCharacterPawn* Pawn = Fighters[Index].Get())
        {
            Pawn->SetVisualHitOffset(bShakeFighter[Index] ? FVector(0.0, bShakeDirection ? 2.5 : -2.5, 0.0) : FVector::ZeroVector);
        }
    }
}

void UFighterFeedbackComponent::TriggerKOSlowMo(float DurationSeconds, float TimeDilation)
{
    SlowMoSeconds = FMath::Max(0.0f, DurationSeconds);
    SlowMoRate = FMath::Clamp(TimeDilation, 0.05f, 1.0f);
}

float UFighterFeedbackComponent::ConsumeSimulationRate(float DeltaSeconds)
{
    if (SlowMoSeconds <= 0.0f)
    {
        return 1.0f;
    }
    SlowMoSeconds = FMath::Max(0.0f, SlowMoSeconds - DeltaSeconds);
    return SlowMoRate;
}

void UFighterFeedbackComponent::ResetPresentation()
{
    SlowMoSeconds = 0.0f;
    if (AFightingCameraActor* View = Camera.Get())
    {
        View->ClearCameraOffsets();
    }
    for (int32 Index = 0; Index < 2; ++Index)
    {
        bShakeFighter[Index] = false;
        if (AFightingCharacterPawn* Pawn = Fighters[Index].Get())
        {
            Pawn->SetVisualHitOffset(FVector::ZeroVector);
        }
    }
}
