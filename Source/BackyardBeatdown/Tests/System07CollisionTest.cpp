#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "TestFighterMoveset.h"
#include "../Presentation/FightingMatchManager.h"
#include "../SimCore/Combat/CombatCollisionSolver.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/PlatformTime.h"
#include "Tests/AutomationEditorCommon.h"

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FVerifySystem07PIE, FAutomationTestBase*, Test, double, Deadline);

bool FVerifySystem07PIE::Update()
{
    UWorld* World = GEditor ? GEditor->PlayWorld : nullptr;
    if (!World || !World->HasBegunPlay())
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
    const auto Point = [](int32 X, int32 Y, int32 Z)
    {
        return FFixedVec3{FFixed32::FromInt(X), FFixed32::FromInt(Y), FFixed32::FromInt(Z)};
    };
    const FFixed32 Five = FFixed32::FromInt(5);
    const FSimCapsule Base{Point(-20, 0, 0), Point(20, 0, 0), Five};
    FFixedVec3 Contact;
    Test->TestTrue(TEXT("Crossing axes produce the midpoint contact"),
        IntersectCapsuleCapsule(Base, {Point(0, -20, 4), Point(0, 20, 4), Five}, Contact) && Contact == Point(0, 0, 2));
    Test->TestTrue(TEXT("Parallel capsules tangent at exactly the summed radius"),
        IntersectCapsuleCapsule(Base, {Point(-10, 10, 0), Point(10, 10, 0), Five}, Contact));
    Test->TestFalse(TEXT("A separated parallel capsule misses"),
        IntersectCapsuleCapsule(Base, {Point(-10, 11, 0), Point(10, 11, 0), Five}, Contact));
    Test->TestTrue(TEXT("A degenerate capsule is a sphere and handles endpoint contact"),
        IntersectCapsuleSphere(Base, {Point(30, 0, 0), Five}, Contact) && Contact == Point(25, 0, 0));

    FMatchStateSnapshot Close = FFightingSimulation{}.GetCurrentSnapshot();
    Close.Fighters[0].Position = Point(-52, 0, 0);
    Close.Fighters[1].Position = Point(52, 0, 0);
    const uint16 LP = InputBit(EInputBit::LP_1);
    const uint16 RK = InputBit(EInputBit::RK_4);
    const uint16 Down = InputBit(EInputBit::Down);
    const uint16 Back = InputBit(EInputBit::Left);
    const auto Step = [&Match](uint16 A, uint16 B, int32 Frames = 1)
    {
        int32 Count = 0;
        for (int32 Frame = 0; Frame < Frames; ++Frame)
        {
            Match->StepSimulation({{A, B}, true}, false);
            Count += Match->GetFrameHits().Count;
        }
        return Count;
    };
    Match->LoadState(Close);
    Step(LP, LP);
    Step(0, 0, 9);
    Test->TestEqual(TEXT("Two active punches both emit a contact"), Step(0, 0), 2);
    const FFrameHits Trade = Match->GetFrameHits();
    Test->TestTrue(TEXT("Both simultaneous events are marked as trades"),
        Trade.Events[0].bIsSimultaneousTrade && Trade.Events[1].bIsSimultaneousTrade &&
        Trade.Events[0].AttackerIndex != Trade.Events[1].AttackerIndex);
    Test->TestEqual(TEXT("The next active frame cannot hit again with the same ID"), Step(0, 0), 0);

    FMatchStateSnapshot Evade = Close;
    Evade.Fighters[1].Position = Point(87, 0, 0);
    Match->LoadState(Evade);
    Step(0, Down);
    int32 Hits = Step(LP, 0);
    Hits += Step(0, 0, 11);
    Test->TestEqual(TEXT("Linear jab misses a defender stepping across its locked line"), Hits, 0);
    Match->LoadState(Evade);
    Step(0, Down);
    Hits = Step(Back | RK, 0);
    Hits += Step(0, 0, 17);
    Test->TestEqual(TEXT("The homing kick tracks and hits the sidestep"), Hits, 1);

    Match->LoadState(Close);
    Step(0, Down, 5);
    Step(LP, Down);
    Test->TestEqual(TEXT("High attacks miss full crouch"), Step(0, Down, 11), 0);
    FMatchStateSnapshot Low = Close;
    Low.Fighters[0].CurrentState = EFighterState::AttackStartup;
    Low.Fighters[0].ActiveMoveID = 2;
    Low.Fighters[0].StateFrame = 13;
    Low.Fighters[1].CurrentState = EFighterState::AttackStartup;
    Low.Fighters[1].ActiveMoveID = 4;
    Low.Fighters[1].StateFrame = 3;
    Match->LoadState(Low);
    Test->TestEqual(TEXT("Low Crush rejects a low whose capsule would touch standing hurtboxes"), Step(0, 0), 0);
    Low.Fighters[1].StateFrame = 0;
    Match->LoadState(Low);
    Test->TestEqual(TEXT("A low connects before Low Crush becomes active"), Step(0, 0), 1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSystem07CollisionTest, "BackyardBeatdown.System07.StrikeCollision",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSystem07CollisionTest::RunTest(const FString&)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (!TestNotNull(TEXT("Transient PIE map"), World))
    {
        return false;
    }
    World->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
    auto* Match = World->SpawnActor<AFightingMatchManager>();
    Match->FighterOneMoveset = MakeTestFighterMoveset(Match);
    Match->FighterTwoMoveset = MakeTestFighterMoveset(Match);
    auto* LowCrush = Match->FighterTwoMoveset->Moves[4].Get();
    LowCrush->CrushProperty = ECrushProperty::LowCrush;
    LowCrush->CrushStartFrame = 4;
    LowCrush->CrushEndFrame = 8;
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FVerifySystem07PIE(this, FPlatformTime::Seconds() + 30));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
