#pragma once

#include "../Data/MoveDataAsset.h"

inline UFighterMovesetDataAsset* MakeTestFighterMoveset(UObject* Outer, bool bIncludeResolutionMoves = false, bool bIncludeGroundMoves = false)
{
    auto* Data = NewObject<UFighterMovesetDataAsset>(Outer);
    const auto Add = [Data](const TCHAR* Tag, uint8 Dir, uint8 Buttons, EEntryContext Context, int32 Startup)
    {
        auto* Move = NewObject<UMoveDataAsset>(Data);
        Move->MoveTag = FName(Tag);
        Move->RequiredDirection = Dir;
        Move->RequiredButtonMask = Buttons;
        Move->AllowedEntryContexts = EntryContextBit(Context);
        Move->StartupFrames = Startup;
        Move->HitstopFrames = 0;
        Data->Moves.Add(Move);
        return Move;
    };
    auto* Jab = Add(TEXT("M_Jab_1"), 0, 1, EEntryContext::Standing, 10);
    auto* Second = Add(TEXT("M_JabString_12"), 0, 2, EEntryContext::Standing, 10);
    auto* Ender = Add(TEXT("M_JabString_12_d4"), 2, 8, EEntryContext::FullCrouch, 14);
    auto* DF1 = Add(TEXT("M_DF1"), 3, 1, EEntryContext::Standing, 13);
    auto* WS4 = Add(TEXT("M_WS4"), 0, 8, EEntryContext::WhileStanding, 11);
    auto* Homing = Add(TEXT("M_Homing_b4"), 4, 8, EEntryContext::Standing, 16);
    Jab->RecoveryFrames = 15;
    Jab->BlockAdvantage = 1;
    Jab->HitAdvantage = 8;
    Second->AllowedEntryContexts = 0;
    Second->BlockAdvantage = -3;
    Second->HitAdvantage = 8;
    Ender->AllowedEntryContexts = 0;
    Ender->HitLevel = EHitLevel::Low;
    Ender->CrushProperty = ECrushProperty::HighCrush;
    Ender->CrushStartFrame = 4;
    Ender->CrushEndFrame = 16;
    DF1->HitLevel = EHitLevel::Mid;
    DF1->BlockAdvantage = -1;
    DF1->HitAdvantage = 6;
    WS4->HitLevel = EHitLevel::Mid;
    WS4->BlockAdvantage = -6;
    WS4->HitAdvantage = 5;
    Homing->TrackingType = ETrackingType::Homing;
    Homing->bLaunchesOnCH = true;
    Homing->CHLaunchVelocity = {2.5, 0.0, 11.0};
    const auto Connect = [](UMoveDataAsset* From, UMoveDataAsset* To, uint8 Direction, uint8 Buttons)
    {
        FStringBranchAuthoring& Branch = From->StringBranches.AddDefaulted_GetRef();
        Branch.TargetMove = To;
        Branch.RequiredDirection = Direction;
        Branch.RequiredButtonMask = Buttons;
        Branch.BufferWindowStartFrame = 5;
        Branch.BufferWindowEndFrame = 18;
        Branch.BranchExecuteFrame = 13;
    };
    Connect(Jab, Second, 0, 2);
    Connect(Second, Ender, 2, 8);
    const auto AddHitbox = [](UMoveDataAsset* Move, FVector Start, FVector End, float Radius)
    {
        FHitboxAuthoring& Hitbox = Move->Hitboxes.AddDefaulted_GetRef();
        Hitbox.ActiveStartFrame = Move->StartupFrames;
        Hitbox.ActiveEndFrame = Move->StartupFrames + Move->ActiveFrames - 1;
        Hitbox.Start = Start;
        Hitbox.End = End;
        Hitbox.Radius = Radius;
    };
    AddHitbox(Jab, {20, 10, 145}, {115, 10, 145}, 14);
    AddHitbox(Second, {20, -10, 145}, {115, -10, 145}, 14);
    AddHitbox(Ender, {15, 0, 15}, {115, 0, 15}, 15);
    AddHitbox(DF1, {20, 0, 110}, {110, 0, 110}, 16);
    AddHitbox(WS4, {15, 0, 105}, {112, 0, 105}, 16);
    AddHitbox(Homing, {10, -40, 140}, {120, 40, 140}, 18);
    if (bIncludeResolutionMoves)
    {
        auto* Launcher = Add(TEXT("M_Launcher_df2"), 3, 2, EEntryContext::Standing, 15);
        Launcher->HitLevel = EHitLevel::Mid;
        Launcher->bLaunchesOnHit = true;
        Launcher->LaunchVelocity = {2.5, 0.0, 11.0};
        AddHitbox(Launcher, {18, 0, 108}, {118, 0, 142}, 19);
        auto* Armor = Add(TEXT("M_PowerCrush_f12"), 6, 3, EEntryContext::Standing, 18);
        Armor->HitLevel = EHitLevel::Mid;
        Armor->bIsPowerCrush = true;
        Armor->ArmorStartFrame = 7;
        Armor->ArmorEndFrame = 17;
        Armor->bIsTornado = true;
        Armor->bIsWallSplat = true;
        AddHitbox(Armor, {20, 0, 117}, {125, 0, 117}, 22);
    }
    if (bIncludeGroundMoves)
    {
        auto* Stomp = Add(TEXT("M_OTG_d3"), 2, 4, EEntryContext::Standing, 16);
        Stomp->bHitsGrounded = true;
        Stomp->HitLevel = EHitLevel::Low;
        Stomp->Damage = 20;
        AddHitbox(Stomp, {14, 0, 15}, {100, 0, 15}, 17);
        auto* Low = Add(TEXT("M_Wakeup_Low"), 0, 4, EEntryContext::Standing, 16);
        Low->WakeupOption = EWakeupOption::WakeupLowKick;
        Low->HitLevel = EHitLevel::Low;
        Low->CrushProperty = ECrushProperty::HighCrush;
        Low->CrushEndFrame = 16;
        Low->bKnocksDownOnCH = true;
        AddHitbox(Low, {16, 0, 17}, {110, 0, 17}, 16);
        auto* Mid = Add(TEXT("M_Wakeup_Mid"), 0, 8, EEntryContext::Standing, 16);
        Mid->WakeupOption = EWakeupOption::WakeupMidKick;
        Mid->HitLevel = EHitLevel::Mid;
        Mid->BlockAdvantage = -9;
        AddHitbox(Mid, {18, 0, 105}, {112, 0, 105}, 18);
        auto* Ankle = Add(TEXT("M_Wakeup_Ankle"), 2, 4, EEntryContext::Standing, 14);
        Ankle->WakeupOption = EWakeupOption::AnkleKick;
        Ankle->HitLevel = EHitLevel::Low;
        Ankle->bEndsInFullCrouch = true;
        AddHitbox(Ankle, {15, 0, 12}, {91, 0, 12}, 14);
        auto* Spring = Add(TEXT("M_Wakeup_Spring"), 0, 12, EEntryContext::Standing, 20);
        Spring->WakeupOption = EWakeupOption::SpringKick;
        Spring->HitLevel = EHitLevel::Mid;
        Spring->BlockAdvantage = -18;
        Spring->RecoveryFrames = 26;
        AddHitbox(Spring, {22, 0, 19}, {110, 0, 19}, 19);
    }
    return Data;
}
