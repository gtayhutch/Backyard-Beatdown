#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "../Presentation/FightingMatchManager.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/PlatformTime.h"
#include "Tests/AutomationEditorCommon.h"

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FVerifySystem01PIE, FAutomationTestBase*, Test, double, Deadline);

bool FVerifySystem01PIE::Update()
{
    UWorld* World = GEditor ? GEditor->PlayWorld : nullptr;
    if (!World || World->WorldType != EWorldType::PIE || !World->HasBegunPlay())
    {
        if (FPlatformTime::Seconds() < Deadline)
        {
            return false;
        }
        Test->AddError(TEXT("Play In Editor did not start."));
        return true;
    }

    TActorIterator<AFightingMatchManager> Manager(World);
    if (!Manager)
    {
        Test->AddError(TEXT("The PIE world is missing its fighting match manager."));
        return true;
    }

    FMatchStateSnapshot Initial{};
    Manager->SaveState(Initial);
    Manager->LoadState(FFightingSimulation{}.GetCurrentSnapshot());
    Manager->Tick(static_cast<float>(kFixedDeltaSeconds * 0.5));
    Test->TestEqual(TEXT("Half a frame does not step the simulation"), Manager->GetCurrentSnapshot().SimFrame, 0);
    Test->TestTrue(TEXT("Half a frame exposes a half interpolation interval"),
        FMath::IsNearlyEqual(Manager->GetRenderAlpha(), 0.5f));
    Manager->Tick(static_cast<float>(kFixedDeltaSeconds * 0.5));
    Test->TestEqual(TEXT("Two halves advance one fixed tick"), Manager->GetCurrentSnapshot().SimFrame, 1);
    Test->TestEqual(TEXT("Presentation keeps the previous frame"), Manager->GetPreviousSnapshot().SimFrame, 0);
    Manager->Tick(0.25f);
    Test->TestEqual(TEXT("A long engine tick advances at most six simulation frames"),
        Manager->GetCurrentSnapshot().SimFrame, 7);
    Test->TestEqual(TEXT("The match clock counts simulation frames"), Manager->GetCurrentSnapshot().MatchTimerFrames, 3593);

    const uint32 BeforeTest = ComputeSnapshotChecksum(Manager->GetCurrentSnapshot());
    Test->TestTrue(TEXT("Frame 600 replays identically"), Manager->RunSystem01DeterminismTest());
    Test->TestEqual(TEXT("Self-test restores the live state"), ComputeSnapshotChecksum(Manager->GetCurrentSnapshot()), BeforeTest);
    Manager->LoadState(Initial);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSystem01DeterminismTest, "BackyardBeatdown.System01.Determinism",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSystem01DeterminismTest::RunTest(const FString& Parameters)
{
    UWorld* TestWorld = FAutomationEditorCommonUtils::CreateNewMap();
    if (!TestNotNull(TEXT("Transient test map"), TestWorld))
    {
        return false;
    }
    TestWorld->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
    if (!TestNotNull(TEXT("Fighting match manager"), TestWorld->SpawnActor<AFightingMatchManager>()))
    {
        return false;
    }

    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FVerifySystem01PIE(this, FPlatformTime::Seconds() + 30));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
