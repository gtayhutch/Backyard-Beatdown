#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "TestFighterMoveset.h"
#include "../Data/StageDataAsset.h"
#include "../Data/ThrowDataAsset.h"
#include "../Presentation/FighterFeedbackComponent.h"
#include "../Presentation/FightingMatchManager.h"
#include "../Presentation/RollbackPlaytest.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Tests/AutomationEditorCommon.h"

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FVerifySystem16PIE, FAutomationTestBase*, Test, double, Deadline);

bool FVerifySystem16PIE::Update()
{
    UWorld* World = GEditor ? GEditor->PlayWorld : nullptr;
    if (!World || !World->HasBegunPlay())
    {
        if (FPlatformTime::Seconds() < Deadline) { return false; }
        Test->AddError(TEXT("PIE failed to start."));
        return true;
    }
    TActorIterator<AFightingMatchManager> Match(World);
    if (!Match)
    {
        Test->AddError(TEXT("Rollback fixture did not spawn."));
        return true;
    }
    const uint32 Before = ComputeSnapshotChecksum(Match->GetCurrentSnapshot());
    const FRollbackStressResult Result = FRollbackPlaytest::RunStressTest(**Match, 3000);
    Test->TestEqual(TEXT("3000 independently confirmed frames were compared"), Result.VerifiedFrames, 3000);
    Test->TestEqual(TEXT("Confirmed snapshot checksums never diverge"), Result.MismatchFrames, 0);
    Test->TestTrue(TEXT("Latency and jitter force real correction within the rollback cap"),
        Result.TotalRollbacks > 0 && Result.MaxDepth <= FRollbackSession::MaxRollbackFrames);
    Test->TestTrue(TEXT("Transport receives and compares periodic checksums"),
        Result.CheckpointsCompared >= 190 && Result.ReportedDesyncs == 0);
    Test->TestEqual(TEXT("The stress test leaves the active local match untouched"),
        ComputeSnapshotChecksum(Match->GetCurrentSnapshot()), Before);

    const FString ReportPattern = FPaths::ProjectLogDir() / TEXT("Desync_*_Frame0.txt");
    TArray<FString> BeforeLogs;
    IFileManager::Get().FindFiles(BeforeLogs, *ReportPattern, true, false);
    const FRollbackStressResult Fault = FRollbackPlaytest::RunStressTest(**Match, 75, true);
    Test->TestTrue(TEXT("An injected state mismatch triggers network checksum events and reports"),
        Fault.MismatchFrames > 0 && Fault.ReportedDesyncs > 0 && Fault.DesyncLogsWritten > 0);
    TArray<FString> AfterLogs;
    IFileManager::Get().FindFiles(AfterLogs, *ReportPattern, true, false);
    bool bNamedFieldFound = false;
    for (const FString& File : AfterLogs)
    {
        if (!BeforeLogs.Contains(File))
        {
            FString Report;
            if (FFileHelper::LoadFileToString(Report, *(FPaths::ProjectLogDir() / File)))
            {
                bNamedFieldFound |= Report.Contains(TEXT("Fighters[0].Health"));
            }
        }
    }
    Test->TestTrue(TEXT("Desync report identifies the divergent fighter and field"), bNamedFieldFound);
    if (Test->TestTrue(TEXT("The active match can start live loopback"), Match->StartRollbackPlaytest()))
    {
        UFighterFeedbackComponent& Feedback = *Match->GetFeedback();
        TSet<uint64> PresentedContacts;
        bool bDuplicate = false;
        const FDelegateHandle Handle = Feedback.OnPresented.AddLambda([&](const FHitPresentationEvent& Event)
        {
            if (Event.Type != EHitPresentationType::NormalHit && Event.Type != EHitPresentationType::Blocked &&
                Event.Type != EHitPresentationType::CounterHit)
            {
                return;
            }
            const uint64 Contact = (uint64{static_cast<uint32>(Event.SimFrame)} << 8) |
                (static_cast<uint64>(Event.Type) << 1) | static_cast<uint64>(Event.AttackerIndex);
            bool bAlreadyPresent = false;
            PresentedContacts.Add(Contact, &bAlreadyPresent);
            bDuplicate |= bAlreadyPresent;
        });
        for (int32 Frame = 0; Frame < 480; ++Frame)
        {
            const uint16 First = Frame < 200 ? InputBit(EInputBit::Right) :
                Frame % 33 == 2 ? InputBit(EInputBit::LP_1) : 0;
            const uint16 Second = Frame < 200 ? InputBit(EInputBit::Left) : InputBit(EInputBit::Heat);
            Match->StepLocalFrame({{First, Second}, true});
            Match->FlushCombatFeedback();
        }
        Feedback.OnPresented.Remove(Handle);
        Test->TestTrue(TEXT("Live loopback dispatches each confirmed contact exactly once"),
            !PresentedContacts.IsEmpty() && !bDuplicate);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSystem16RollbackTest, "BackyardBeatdown.System16.RollbackPIE",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSystem16RollbackTest::RunTest(const FString& Parameters)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    AFightingMatchManager* Match = World ? World->SpawnActor<AFightingMatchManager>() : nullptr;
    if (!TestNotNull(TEXT("Rollback fixture"), Match)) { return false; }
    auto* Moves = MakeTestFighterMoveset(Match, true, true);
    auto* Throw = NewObject<UThrowDataAsset>(Moves);
    Moves->Throws.Add(Throw);
    Moves->Moves[7]->bIsHeatEngager = true;
    Match->FighterOneMoveset = Match->FighterTwoMoveset = Moves;
    auto* Stage = NewObject<UStageDataAsset>(Match);
    Stage->PolygonVertices = {{-280, -240}, {280, -240}, {280, 240}, {-280, 240}};
    Stage->SegmentProperties.Init(EWallProperty::Standard, 4);
    Match->StageDataAsset = Stage;
    Match->bEnableMatchFlow = true;
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FVerifySystem16PIE(this, FPlatformTime::Seconds() + 30));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
