#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "TestFighterMoveset.h"
#include "../Data/StageDataAsset.h"
#include "../Data/ThrowDataAsset.h"
#include "../Presentation/CombatTestGameMode.h"
#include "../Presentation/FightingCameraActor.h"
#include "../Presentation/FightingMatchManager.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/PlatformTime.h"
#include "Tests/AutomationEditorCommon.h"

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FVerifySystem12PIE, FAutomationTestBase*, Test, double, Deadline);

bool FVerifySystem12PIE::Update()
{
    UWorld* World = GEditor ? GEditor->PlayWorld : nullptr;
    if (!World || !World->HasBegunPlay())
    {
        if (FPlatformTime::Seconds() < Deadline) { return false; }
        Test->AddError(TEXT("PIE failed to start."));
        return true;
    }
    TActorIterator<AFightingMatchManager> Match(World);
    TActorIterator<AFightingCameraActor> Camera(World);
    if (!Match || !Camera || !World->GetFirstPlayerController())
    {
        Test->AddError(TEXT("The camera or match failed to initialize."));
        return true;
    }
    Test->TestTrue(TEXT("The dynamic camera owns the view target"), World->GetFirstPlayerController()->GetViewTarget() == *Camera);
    Test->TestNull(TEXT("The combat test view has no default player pawn"), World->GetFirstPlayerController()->GetPawn());
    const auto& State = Match->GetCurrentSnapshot();
    const auto Settle = [&Camera]()
    {
        Camera->Tick(0.25f);
        Camera->Tick(0.25f);
        Camera->Tick(0.25f);
    };
    auto Start = FFightingSimulation{}.GetCurrentSnapshot();
    Start.Fighters[0].Position.X = FFixed32::FromInt(-52);
    Start.Fighters[1].Position.X = FFixed32::FromInt(52);
    Match->LoadState(Start);
    Settle();
    const FVector StartNormal = Camera->GetOrbitNormal();
    uint16 Up = InputBit(EInputBit::Up);
    const auto Step = [&Camera, &Match](uint16 P1, uint16 P2 = 0, bool bReplay = false, float RenderDelta = 1.0f / 60.0f)
    {
        Match->StepSimulation({{P1, P2}, true}, bReplay);
        Camera->Tick(RenderDelta);
    };
    Step(Up); Step(0);
    bool bSmooth = true;
    bool bSawOpposite = false;
    FVector Last = Camera->GetOrbitNormal();
    for (int32 Frame = 0; Frame < 245; ++Frame)
    {
        Step(Up);
        const FVector Current = Camera->GetOrbitNormal();
        bSmooth &= FVector::DotProduct(Last, Current) > 0.99;
        bSawOpposite |= FVector::DotProduct(StartNormal, Current) < -0.9;
        Last = Current;
    }
    Test->TestTrue(TEXT("Continuous sidewalk orbits through the far hemisphere without jumps"), bSmooth && bSawOpposite);
    const uint32 OrbitHash = ComputeSnapshotChecksum(State);
    Match->LoadState(Start);
    Step(Up, 0, true, 0.003f); Step(0, 0, true, 0.003f);
    for (int32 Frame = 0; Frame < 245; ++Frame)
    {
        Step(Up, 0, true, 0.003f);
    }
    Test->TestEqual(TEXT("Camera render rate cannot change deterministic input orientation"), ComputeSnapshotChecksum(State), OrbitHash);

    Match->LoadState(Start);
    Settle();
    const FVector BeforeThrow = Camera->GetOrbitNormal();
    const uint16 Command = InputBit(EInputBit::Right) | InputBit(EInputBit::LP_1) | InputBit(EInputBit::RP_2);
    Step(Command);
    for (int32 Frame = 0; Frame < 78; ++Frame)
    {
        Step(0);
    }
    Test->TestTrue(TEXT("Command throw swaps fighters and keeps the camera on its original side"),
        State.Fighters[0].Position.X > State.Fighters[1].Position.X && FVector::DotProduct(BeforeThrow, Camera->GetOrbitNormal()) > 0.99);
    Step(InputBit(EInputBit::Left));
    Test->TestTrue(TEXT("Forward input flips as soon as the throw swaps sides"),
        State.Fighters[0].InputBuffer.GetFrame().NumpadDir == ENumpadDir::Forward);

    Match->LoadState(Start);
    Settle();
    const FVector LowFocus = Camera->GetFocusPoint();
    const float CloseFOV = Camera->GetCameraComponent()->FieldOfView;
    auto High = Start;
    High.Fighters[1].Position.Z = FFixed32::FromInt(210);
    Match->LoadState(High);
    Settle();
    const FVector HighFocus = Camera->GetFocusPoint();
    Test->TestTrue(TEXT("A high juggle raises the focus and widens framing"),
        HighFocus.Z > LowFocus.Z + 70.0 && Camera->GetCameraComponent()->FieldOfView > CloseFOV);
    const FTransform View = Camera->GetActorTransform();
    const double HorizontalTangent = FMath::Tan(FMath::DegreesToRadians(Camera->GetCameraComponent()->FieldOfView * 0.5));
    for (int32 Fighter = 0; Fighter < 2; ++Fighter)
    {
        const FVector Center = High.Fighters[Fighter].Position.ToFVector() + FVector(0, 0, 88);
        const FVector Projected = View.InverseTransformPosition(Center);
        Test->TestTrue(TEXT("Fighter torso remains within a 16:9 camera frame"), Projected.X > 0.0 &&
            FMath::Abs(Projected.Y) <= Projected.X * HorizontalTangent &&
            FMath::Abs(Projected.Z) <= Projected.X * HorizontalTangent * 9.0 / 16.0);
    }
    auto AtWall = Start;
    AtWall.Fighters[0].Position.Y = AtWall.Fighters[1].Position.Y = FFixed32::FromInt(340);
    Match->LoadState(AtWall);
    Settle();
    const FBakedStage& Stage = Match->GetBakedStage();
    Test->TestTrue(TEXT("Wall framing keeps the camera inside its stage margin"), FStageCollisionSolver::ContainsCylinder(
        Stage, FFixedVec3::FromFVector(Camera->GetActorLocation()).GetXY(), FFixed32::FromFloat(Camera->WallMargin)));
    Camera->AddCameraOffset(FVector(0, 30, 0), FRotator(1, 0, 0), -2.0f);
    const float BeforePulse = Camera->GetCameraComponent()->FieldOfView;
    Camera->Tick(0.0f);
    Test->TestTrue(TEXT("The additive camera hook applies its FOV pulse"), Camera->GetCameraComponent()->FieldOfView < BeforePulse);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSystem12CameraTest, "BackyardBeatdown.System12.FightingCamera",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSystem12CameraTest::RunTest(const FString&)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (!TestNotNull(TEXT("Transient PIE map"), World)) { return false; }
    World->GetWorldSettings()->DefaultGameMode = ACombatTestGameMode::StaticClass();
    auto* Match = World->SpawnActor<AFightingMatchManager>();
    auto* Camera = World->SpawnActor<AFightingCameraActor>();
    Camera->MatchManager = Match;
    Match->FighterOneMoveset = MakeTestFighterMoveset(Match, true, true);
    auto* Throw = NewObject<UThrowDataAsset>(Match->FighterOneMoveset);
    Throw->Category = EThrowCategory::Command;
    Throw->RequiredDirection = 6;
    Throw->RequiredButtonMask = 3;
    Throw->bSideSwitchOnComplete = true;
    Match->FighterOneMoveset->Throws = {Throw};
    auto* Stage = NewObject<UStageDataAsset>(Match);
    Stage->PolygonVertices = {{-400, -400}, {400, -400}, {400, 400}, {-400, 400}};
    Stage->SegmentProperties.Init(EWallProperty::Standard, 4);
    Match->StageDataAsset = Stage;
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FVerifySystem12PIE(this, FPlatformTime::Seconds() + 30));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
