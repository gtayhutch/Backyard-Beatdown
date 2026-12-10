#include "ThrowDataAsset.h"

DEFINE_LOG_CATEGORY_STATIC(LogThrowData, Log, All);

bool UThrowDataAsset::Bake(int32 ThrowID, FBakedThrow& OutThrow) const
{
    const int64 Total = int64{StartupFrames} + ActiveFrames + WhiffRecoveryFrames;
    if (RequiredDirection > 9 || RequiredButtonMask == 0 || RequiredButtonMask > 15 ||
        RequiredMotion > EMotionType::JustFrame || Category > EThrowCategory::BackThrow ||
        BreakButton > EThrowBreakButton::Unbreakable || EndKnockdownOrientation > 3 ||
        StartupFrames < 1 || ActiveFrames < 1 || WhiffRecoveryFrames < 0 || Total > MAX_int32 ||
        !FMath::IsFinite(ThrowRange) || ThrowRange < 0.001f ||
        !FMath::IsFinite(MaxAngleToleranceDeg) || MaxAngleToleranceDeg < 0.0f || MaxAngleToleranceDeg > 180.0f ||
        BreakWindowFrames < 1 || TotalLockFrames <= BreakWindowFrames || Damage < 0 ||
        BreakAttackerAdvantage < -21 || BreakAttackerAdvantage > 21)
    {
        UE_LOG(LogThrowData, Error, TEXT("Throw '%s' has invalid input, range, timing, or damage."), *GetPathName());
        return false;
    }
    FBakedThrow Entry;
    Entry.ThrowID = ThrowID;
    Entry.RequiredDirection = RequiredDirection;
    Entry.RequiredButtonMask = RequiredButtonMask;
    Entry.RequiredMotion = RequiredMotion;
    Entry.Category = Category;
    Entry.BreakButton = BreakButton;
    Entry.EndKnockdownOrientation = EndKnockdownOrientation;
    Entry.StartupFrames = StartupFrames;
    Entry.ActiveFrames = ActiveFrames;
    Entry.WhiffRecoveryFrames = WhiffRecoveryFrames;
    Entry.ThrowRange = FFixed32::FromFloat(ThrowRange);
    Entry.MaxAngleToleranceDeg = FFixed32::FromFloat(MaxAngleToleranceDeg);
    Entry.BreakWindowFrames = BreakWindowFrames;
    Entry.TotalLockFrames = TotalLockFrames;
    Entry.Damage = Damage;
    Entry.BreakAttackerAdvantage = BreakAttackerAdvantage;
    Entry.bTriggersWallSplat = bTriggersWallSplat;
    Entry.bSideSwitchOnComplete = bSideSwitchOnComplete;
    OutThrow = Entry;
    return true;
}
