#include "BackyardComboSettings.h"

namespace
{
    const TCHAR* GetInputLabel(EBackyardAction Input)
    {
        switch (Input)
        {
            case EBackyardAction::LightStrike: return TEXT("J");
            case EBackyardAction::HeavyStrike: return TEXT("K");
            case EBackyardAction::Kick: return TEXT("L");
            default: return TEXT("?");
        }
    }
}

const FBackyardComboLink* UBackyardComboSettings::FindLink(FName After, EBackyardAction Input, int32 Index) const
{
    return Links.FindByPredicate([After, Input, Index](const FBackyardComboLink& Link)
    {
        return Link.Supports(Index) && !Link.Step.IsNone() && Link.After == After && Link.Input == Input;
    });
}

const FBackyardComboLink* UBackyardComboSettings::FindStep(FName Step) const
{
    return Step.IsNone() ? nullptr : Links.FindByPredicate([Step](const FBackyardComboLink& Link)
    {
        return Link.Step == Step;
    });
}

double UBackyardComboSettings::GetRequiredHitStun(FName After, int32 Index) const
{
    double HitStun = 0;
    for (const FBackyardComboLink& Link : Links)
    {
        if (Link.Supports(Index) && !Link.Step.IsNone() && Link.After == After)
        {
            const double LinkTime = FMath::Max(Link.DelayAfterHit, Link.LatestInputAfterHit) + Link.Startup;
            HitStun = FMath::Max(HitStun, LinkTime + 0.04);
        }
    }
    return HitStun;
}

FString UBackyardComboSettings::DescribeInputs(const FBackyardComboLink& Link) const
{
    FString Inputs = GetInputLabel(Link.Input);
    FName Previous = Link.After;
    for (int32 i = 0; i <= Links.Num(); ++i)
    {
        const FBackyardComboLink* Prior = FindStep(Previous);
        if (!Prior)
        {
            const int64 Input = StaticEnum<EBackyardAction>()->GetValueByNameString(Previous.ToString());
            return FString(GetInputLabel(static_cast<EBackyardAction>(Input))) + TEXT("  >  ") + Inputs;
        }
        Inputs = FString(GetInputLabel(Prior->Input)) + TEXT("  >  ") + Inputs;
        Previous = Prior->After;
    }
    return Inputs;
}
