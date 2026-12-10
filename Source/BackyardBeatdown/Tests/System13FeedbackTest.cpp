#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "TestFighterMoveset.h"
#include "../Data/StageDataAsset.h"
#include "../Data/ThrowDataAsset.h"
#include "../Presentation/FighterFeedbackComponent.h"
#include "../Presentation/FightingCameraActor.h"
#include "../Presentation/FightingCharacterPawn.h"
#include "../Presentation/FightingMatchManager.h"
#include "Animation/AnimSequence.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "EngineUtils.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/PlatformTime.h"
#include "Tests/AutomationEditorCommon.h"

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FVerifySystem13PIE, FAutomationTestBase*, Test, double, Deadline);

bool FVerifySystem13PIE::Update()
{
    UWorld* World = GEditor ? GEditor->PlayWorld : nullptr;
    if (!World || !World->HasBegunPlay())
    {
        if (FPlatformTime::Seconds() < Deadline) { return false; }
        Test->AddError(TEXT("PIE failed to start."));
        return true;
    }
    TActorIterator<AFightingMatchManager> Match(World);
    TActorIterator<AFightingCharacterPawn> Pawn(World);
    TActorIterator<AFightingCameraActor> Camera(World);
    if (!Match || !Pawn || !Camera)
    {
        Test->AddError(TEXT("Combat feedback fixture did not spawn."));
        return true;
    }
    UFighterFeedbackComponent& Feedback = *Match->GetFeedback();
    TArray<FHitPresentationEvent> Events;
    const FDelegateHandle Handle = Feedback.OnPresented.AddLambda([&Events](const FHitPresentationEvent& Event) { Events.Add(Event); });
    const uint16 LP = InputBit(EInputBit::LP_1), RP = InputBit(EInputBit::RP_2);
    const uint16 Back = InputBit(EInputBit::Right);
    const uint16 Up = InputBit(EInputBit::Up);
    const auto Step = [&Match](uint16 P1 = 0, uint16 P2 = 0, int32 Count = 1, bool bReplay = false)
    {
        for (int32 Frame = 0; Frame < Count; ++Frame)
        {
            Match->StepSimulation({{P1, P2}, true}, bReplay);
        }
    };
    FMatchStateSnapshot Start = FFightingSimulation{}.GetCurrentSnapshot();
    Start.Fighters[0].Position.X = FFixed32::FromInt(-52);
    Start.Fighters[1].Position.X = FFixed32::FromInt(52);
    const auto& State = Match->GetCurrentSnapshot();
    const auto Seed = [&Match](FFighterSimState& Fighter, int32 Move, int32 Frame = -1)
    {
        Fighter.CurrentState = EFighterState::AttackStartup;
        Fighter.ActiveMoveID = Move;
        Fighter.StateFrame = Frame >= 0 ? Frame : Match->GetBakedMoveset(0).GetMove(Move)->StartupFrames - 1;
    };

    auto Impact = Start;
    Seed(Impact.Fighters[0], 0);
    Match->LoadState(Impact);
    Step(0, Up);
    const FFixedVec3 Contact = Match->GetFrameHits().Events[0].ContactPoint;
    const uint32 ImpactHash = ComputeSnapshotChecksum(State);
    Test->TestTrue(TEXT("Events wait for a presentation flush"), Events.IsEmpty());
    Match->FlushCombatFeedback();
    Test->TestTrue(TEXT("Normal hit reaches presentation at the simulation contact point"),
        Events.Num() == 1 && Events[0].Type == EHitPresentationType::NormalHit && Events[0].WorldLocation == Contact.ToFVector());
    Test->TestTrue(TEXT("Jab starts ten frozen ticks for both fighters"),
        State.Fighters[0].HitstopFrames == 10 && State.Fighters[1].HitstopFrames == 10);
    const double Shake = Pawn->MeshComp->GetRelativeLocation().Y;
    const auto FrozenPosition = State.Fighters[1].Position;
    FMatchStateSnapshot Frozen;
    Match->SaveState(Frozen);
    Step(RP);
    Match->FlushCombatFeedback();
    const double OppositeShake = Pawn->MeshComp->GetRelativeLocation().Y;
    Test->TestTrue(FString::Printf(TEXT("The defender mesh shakes without changing simulation position (%.4f, %.4f, fixed %d)"),
        Shake, OppositeShake, State.Fighters[1].Position == FrozenPosition),
        FMath::IsNearlyEqual(FMath::Abs(Shake), 2.5, 0.01) && FMath::IsNearlyEqual(OppositeShake, -Shake, 0.01) &&
        State.Fighters[1].Position == FrozenPosition);
    Test->TestTrue(TEXT("Fresh follow-up input is captured while state and movement are frozen"),
        State.Fighters[0].QueuedStringMoveID == 1 && State.Fighters[0].StateFrame == 10 && State.Fighters[1].StateFrame == 0);
    Step(0, 0, 9);
    Test->TestTrue(TEXT("Ten full ticks leave the attack frame unchanged"),
        State.Fighters[0].StateFrame == 10 && State.Fighters[0].HitstopFrames == 0);
    Step(0, 0, 3);
    Test->TestTrue(TEXT("The frozen follow-up executes on its authored branch frame"), State.Fighters[0].ActiveMoveID == 1 &&
        State.Fighters[0].CurrentState == EFighterState::AttackStartup && State.Fighters[0].StateFrame == 0);
    const uint32 BranchHash = ComputeSnapshotChecksum(State);
    Match->LoadState(Frozen);
    Step(RP, 0, 1, true);
    Step(0, 0, 12, true);
    Test->TestEqual(TEXT("Freeze counters and string queue replay byte-identically"), ComputeSnapshotChecksum(State), BranchHash);
    Match->LoadState(Impact);
    Events.Reset();
    Step(0, Up, 1, true);
    Match->FlushCombatFeedback();
    Test->TestTrue(TEXT("Replayed impact produces matching simulation and no presentation events"),
        Events.IsEmpty() && ComputeSnapshotChecksum(State) == ImpactHash);

    const auto CheckOutcome = [&Match, &Events, &Step, &Seed](FMatchStateSnapshot Setup, int32 Move,
        uint16 Defense, EHitPresentationType Outcome)
    {
        Seed(Setup.Fighters[0], Move);
        Match->LoadState(Setup);
        Events.Reset();
        Step(0, Defense);
        Match->FlushCombatFeedback();
        return Events.ContainsByPredicate([Outcome](const FHitPresentationEvent& Event) { return Event.Type == Outcome; });
    };
    Test->TestTrue(TEXT("Blocked attacks dispatch through the guard route"), CheckOutcome(Start, 0, Back, EHitPresentationType::Blocked));
    auto Counter = Start;
    Seed(Counter.Fighters[1], 3, 3);
    Test->TestTrue(TEXT("Counter-hit launches use their own event and global hitstop"),
        CheckOutcome(Counter, 5, 0, EHitPresentationType::CounterHit) && State.GlobalHitstopFrames == 16);
    auto Armor = Start;
    Seed(Armor.Fighters[1], 7, 9);
    Test->TestTrue(TEXT("Power Crush armor has a separate event"), CheckOutcome(Armor, 3, 0, EHitPresentationType::PowerCrushAbsorb));
    auto Wall = Counter;
    Wall.Fighters[0].Position.X = FFixed32::FromInt(256);
    Wall.Fighters[1].Position.X = FFixed32::FromInt(360);
    Match->LoadState(Wall);
    Camera->Tick(0.25f);
    Camera->Tick(0.25f);
    Camera->Tick(0.25f);
    const float BeforePulse = Camera->GetCameraComponent()->FieldOfView;
    Test->TestTrue(TEXT("Wall splats dispatch a secondary event"), CheckOutcome(Wall, 7, 0, EHitPresentationType::WallSplat));
    Camera->Tick(0.0f);
    Test->TestTrue(TEXT("Impact feedback reaches the camera offset hook"), Camera->GetCameraComponent()->FieldOfView < BeforePulse);

    auto Locked = Start;
    Locked.Fighters[0].CurrentState = Locked.Fighters[1].CurrentState = EFighterState::ThrowLocked;
    Locked.ThrowLock.bActive = true;
    Locked.ThrowLock.AttackerIndex = 0;
    Locked.ThrowLock.ThrowID = 0;
    Locked.ThrowLock.EffectiveBreak = EThrowBreakButton::Both_12;
    Locked.ThrowLock.EffectiveBreakWindow = 20;
    Locked.ThrowLock.LockFrame = 12;
    Locked.GlobalHitstopFrames = 3;
    Match->LoadState(Locked);
    Events.Reset();
    Step(0, LP | RP);
    Match->FlushCombatFeedback();
    Test->TestTrue(TEXT("Fresh throw-break input remains effective in global freeze"),
        !State.ThrowLock.bActive && State.Fighters[1].CurrentState == EFighterState::ThrowBreak &&
        Events.Num() == 1 && Events[0].Type == EHitPresentationType::ThrowBreak);

    auto Partial = Start;
    Partial.Fighters[0].HitstopFrames = 3;
    Partial.Fighters[1].Position.X = FFixed32::FromInt(24);
    Match->LoadState(Partial);
    Step(Back, InputBit(EInputBit::Left), 3);
    Test->TestTrue(TEXT("Unfrozen movement and push collision leave the frozen fighter fixed"),
        State.Fighters[0].Position == Partial.Fighters[0].Position &&
        State.Fighters[0].StateFrame == 0 && State.Fighters[1].StateFrame > 0);

    auto KO = Start;
    KO.Fighters[1].Health = 1;
    Test->TestTrue(TEXT("A KO emits a round event and slows only the local accumulator"),
        CheckOutcome(KO, 0, Up, EHitPresentationType::RoundKO) && Feedback.ConsumeSimulationRate(0.1f) == 0.25f);
    Test->TestTrue(TEXT("System 01 determinism regression still passes"), Match->RunSystem01DeterminismTest());
    Feedback.OnPresented.Remove(Handle);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSystem13FeedbackTest, "BackyardBeatdown.System13.HitstopFeedback",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSystem13FeedbackTest::RunTest(const FString&)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (!TestNotNull(TEXT("Transient PIE map"), World)) { return false; }
    World->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
    auto* Match = World->SpawnActor<AFightingMatchManager>();
    auto* Pawn = World->SpawnActor<AFightingCharacterPawn>();
    Pawn->FighterIndex = 1;
    Pawn->MatchManager = Match;
    auto* Camera = World->SpawnActor<AFightingCameraActor>();
    Camera->MatchManager = Match;
    Match->FighterOneMoveset = MakeTestFighterMoveset(Match, true, true);
    Match->FighterTwoMoveset = MakeTestFighterMoveset(Match, true, true);
    for (UMoveDataAsset* Move : Match->FighterOneMoveset->Moves)
    {
        Move->HitstopFrames = Move == Match->FighterOneMoveset->Moves[0] ? 10 : 12;
    }
    Match->FighterOneMoveset->Throws = {NewObject<UThrowDataAsset>(Match->FighterOneMoveset)};
    auto* Stage = NewObject<UStageDataAsset>(Match);
    Stage->PolygonVertices = {{-400, -400}, {400, -400}, {400, 400}, {-400, 400}};
    Stage->SegmentProperties.Init(EWallProperty::Standard, 4);
    Match->StageDataAsset = Stage;
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FVerifySystem13PIE(this, FPlatformTime::Seconds() + 30));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
