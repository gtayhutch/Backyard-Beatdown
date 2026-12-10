#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "TestFighterMoveset.h"
#include "../Presentation/FightingMatchManager.h"
#include "../SimCore/Combat/MoveRouter.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/PlatformTime.h"
#include "Tests/AutomationEditorCommon.h"

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FVerifySystem05PIE, FAutomationTestBase*, Test, double, Deadline);

bool FVerifySystem05PIE::Update()
{
    UWorld* World = GEditor ? GEditor->PlayWorld : nullptr;
    if (!World || !World->HasBegunPlay() || World->WorldType != EWorldType::PIE)
    {
        if (FPlatformTime::Seconds() < Deadline)
        {
            return false;
        }
        Test->AddError(TEXT("PIE failed to start."));
        return true;
    }
    TActorIterator<AFightingMatchManager> Match(World);
    if (!Match)
    {
        Test->AddError(TEXT("PIE match is missing."));
        return true;
    }
    const FBakedMoveset& Moves = Match->GetBakedMoveset(0);
    if (!Test->TestEqual(TEXT("Match baked the six assigned moves"), Moves.Num(), 6))
    {
        return true;
    }
    const auto Route = [&Moves](FMoveRouteContext Context, uint16 Mask)
    {
        FInputRingBuffer Input;
        const FFixedVec2 Right{FFixed32::FromInt(1), {}};
        Input.Push(Mask, Right, Right);
        return FMoveRouter::ResolveMove(Moves, Context, Input);
    };
    const uint16 LP = InputBit(EInputBit::LP_1);
    const uint16 RP = InputBit(EInputBit::RP_2);
    const uint16 RK = InputBit(EInputBit::RK_4);
    const uint16 Down = InputBit(EInputBit::Down);
    const uint16 Right = InputBit(EInputBit::Right);
    const uint16 Left = InputBit(EInputBit::Left);
    Test->TestEqual(TEXT("Standing jab"), Route({}, LP).MoveID, 0);
    Test->TestEqual(TEXT("Specific df command outranks the jab"), Route({}, Down | Right | LP).MoveID, 3);
    Test->TestEqual(TEXT("While-standing kick"), Route({EEntryContext::WhileStanding}, RK).MoveID, 4);
    const auto Second = Route({EEntryContext::Standing, 0, 0, 10}, RP);
    Test->TestTrue(TEXT("The first branch queues its exact execution frame"), Second.MoveID == 1 && Second.BranchExecuteFrame == 13);
    Test->TestEqual(TEXT("The directional low ender is available"), Route({EEntryContext::Standing, 0, 1, 12}, Down | RK).MoveID, 2);
    Test->TestEqual(TEXT("A late follow-up is rejected"), Route({EEntryContext::Standing, 0, 0, 19}, RP).MoveID, -1);
    Test->TestTrue(TEXT("Back 4 resolves a homing counter-hit launcher"),
        Route({}, Left | RK).MoveID == 5 && Moves.GetMove(5)->TrackingType == ETrackingType::Homing && Moves.GetMove(5)->bLaunchesOnCH);
    auto* Invalid = MakeTestFighterMoveset(GetTransientPackage());
    Invalid->Moves[1]->StringBranches[0].TargetMove = Invalid->Moves[0];
    Test->AddExpectedError(TEXT("String branches contain a cycle"), EAutomationExpectedErrorFlags::Contains, 1);
    FBakedMoveset Untouched = Moves;
    Test->TestFalse(TEXT("Circular movesets are rejected atomically"), BakeMoveset(Invalid, Untouched));
    Test->TestEqual(TEXT("The old immutable data survives a rejected bake"), Untouched.Num(), 6);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSystem05MovesetTest, "BackyardBeatdown.System05.MovesetRouting",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSystem05MovesetTest::RunTest(const FString&)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (!TestNotNull(TEXT("Transient PIE map"), World))
    {
        return false;
    }
    World->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
    auto* Match = World->SpawnActor<AFightingMatchManager>();
    Match->FighterOneMoveset = MakeTestFighterMoveset(Match);
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FVerifySystem05PIE(this, FPlatformTime::Seconds() + 30));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
