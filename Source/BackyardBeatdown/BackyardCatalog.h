#pragma once

#include "CoreMinimal.h"

namespace BackyardCatalog
{
    inline constexpr const TCHAR* FighterNames[] = {
        TEXT("Hillbilly"), TEXT("Liberal"), TEXT("Latino"), TEXT("Gopnik")
    };
    inline constexpr const TCHAR* FighterFolders[] = {
        TEXT("Bubba2"), TEXT("Liberal"), TEXT("Latino"), TEXT("Gopnik")
    };
    static_assert(UE_ARRAY_COUNT(FighterFolders) == UE_ARRAY_COUNT(FighterNames));

    struct FFightingStyle
    {
        const TCHAR* Name;
        const TCHAR* Light;
        const TCHAR* Heavy;
        const TCHAR* Kick;
        const TCHAR* Counter;
        const TCHAR* FollowLight;
        const TCHAR* FollowKick;
        const TCHAR* FollowHeavy;
        const TCHAR* Signature;
    };

    inline constexpr FFightingStyle Styles[] = {
        { TEXT("Power brawler"), TEXT("HookBody_L_IP"), TEXT("HookHead_R_IP"), TEXT("FrontKick_Havy"), TEXT("UppercutHead_R_IP"),
          TEXT("PunchBody_R_IP"), TEXT("LowKick_L"), TEXT("OverHead_L_IP"), TEXT("SuperMan_Punch_R") },
        { TEXT("Taekwondo"), TEXT("BackFist_L"), TEXT("PunchHead_R_IP"), TEXT("SideKick"), TEXT("HookHead_R_IP"),
          TEXT("JabBody_L_IP"), TEXT("HightKick_R"), TEXT("BackFist_R"), TEXT("SpiningHookKick") },
        { TEXT("Pressure boxing"), TEXT("JabHead_L_IP"), TEXT("HookBody_R_IP"), TEXT("LowKick_L"), TEXT("UppercutHead_L_IP"),
          TEXT("HookBody_R_IP"), TEXT("FrontKick_R"), TEXT("HookHead_L_IP"), TEXT("UppercutHead_R_IP") },
        { TEXT("Freestyle"), TEXT("BackFist_R"), TEXT("SuperMan_Punch_R"), TEXT("MiddleKick_L"), TEXT("HookBody_L_IP"),
          TEXT("JabHead_L_IP"), TEXT("HightKick_L"), TEXT("OverHead_R_IP"), TEXT("AxeKick") },
    };
    static_assert(UE_ARRAY_COUNT(Styles) == UE_ARRAY_COUNT(FighterNames));
    inline constexpr const TCHAR* ArenaNames[] = {
        TEXT("Construction Yard"), TEXT("Warehouse"), TEXT("Trailer Park")
    };
    inline constexpr const TCHAR* ArenaPaths[] = {
        TEXT("/Game/Maps/ConstructionYard"), TEXT("/Game/Maps/Warehouse"), TEXT("/Game/Maps/TrailerPark")
    };
    inline constexpr int32 FighterCount = UE_ARRAY_COUNT(FighterNames);
    inline constexpr int32 ArenaCount = UE_ARRAY_COUNT(ArenaNames);
    static_assert(ArenaCount == UE_ARRAY_COUNT(ArenaPaths));
}
