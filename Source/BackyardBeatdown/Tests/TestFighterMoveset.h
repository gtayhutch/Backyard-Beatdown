#pragma once

#include "../Data/MoveDataAsset.h"

inline UFighterMovesetDataAsset* MakeTestFighterMoveset(UObject* Outer)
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
    return Data;
}
