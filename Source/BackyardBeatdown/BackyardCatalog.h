#pragma once

#include "CoreMinimal.h"

namespace BackyardCatalog
{
    inline constexpr const TCHAR* FighterNames[] = {
        TEXT("Survivor"), TEXT("Bubba"), TEXT("Ranger"), TEXT("Scout")
    };
    inline constexpr const TCHAR* ArenaNames[] = {
        TEXT("Construction Yard"), TEXT("Warehouse")
    };
    inline constexpr const TCHAR* ArenaPaths[] = {
        TEXT("/Game/Maps/ConstructionYard"), TEXT("/Game/Maps/Warehouse")
    };
    inline constexpr int32 FighterCount = UE_ARRAY_COUNT(FighterNames);
    inline constexpr int32 ArenaCount = UE_ARRAY_COUNT(ArenaNames);
    static_assert(ArenaCount == UE_ARRAY_COUNT(ArenaPaths));
}
