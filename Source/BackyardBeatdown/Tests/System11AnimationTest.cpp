#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "TestFighterMoveset.h"
#include "../Data/StageDataAsset.h"
#include "../EditorTools/FighterAnimBaker.h"
#include "../Presentation/FightingAnimInstance.h"
#include "../Presentation/FightingCharacterPawn.h"
#include "../Presentation/FightingMatchManager.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Tests/AutomationEditorCommon.h"

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FVerifySystem11PIE, FAutomationTestBase*, Test, double, Deadline);

bool FVerifySystem11PIE::Update()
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
    if (!Match || !Pawn || !Pawn->GetFightingAnimInstance())
    {
        Test->AddError(TEXT("The native fighter presentation did not initialize."));
        return true;
    }
    UFightingAnimInstance& Anim = *Pawn->GetFightingAnimInstance();
    Test->TestTrue(TEXT("Animation root motion is ignored at runtime"), Anim.IgnoresEngineRootMotion());
    const auto SyncPose = [&Pawn]()
    {
        Pawn->RefreshFromMatch();
        Pawn->MeshComp->TickAnimation(static_cast<float>(kFixedDeltaSeconds), false);
        Pawn->MeshComp->RefreshBoneTransforms();
    };
    auto Setup = FFightingSimulation{}.GetCurrentSnapshot();
    Match->LoadState(Setup);
    const uint16 Heavy = InputBit(EInputBit::Right) | InputBit(EInputBit::LP_1) | InputBit(EInputBit::RP_2);
    Match->SetDebugMovementInput({{Heavy, 0}, true});
    IConsoleManager::Get().ProcessUserConsoleInput(TEXT("Sim.Pause"), *GLog, World);
    IConsoleManager::Get().ProcessUserConsoleInput(TEXT("Sim.StepOneFrame"), *GLog, World);
    Match->SetDebugMovementInput({{}, true});
    const auto Step = [&Match, &SyncPose](int32 Count)
    {
        for (int32 Frame = 0; Frame < Count; ++Frame)
        {
            Match->StepPausedFrame();
            SyncPose();
        }
    };
    Step(5);
    const auto& Fighter = Match->GetCurrentSnapshot().Fighters[0];
    Test->TestTrue(TEXT("Pause and single frame stepping advance the selected pose"),
        Match->IsSimulationPaused() && Fighter.StateFrame == 5 && Anim.StateFrame == 5 &&
        FMath::IsNearlyEqual(Anim.ExplicitAnimTime, 5.0f / kSimTickRate));
    Match->Tick(0.1f);
    Test->TestEqual(TEXT("Ordinary ticks cannot advance paused simulation"), Fighter.StateFrame, 5);
    Step(7);
    FMatchStateSnapshot AtTwelve;
    Match->SaveState(AtTwelve);
    const FVector Position = Pawn->GetActorLocation();
    const FTransform Hand = Pawn->MeshComp->GetSocketTransform(TEXT("hand_r"), RTS_Component);
    Step(13);
    const FTransform LaterHand = Pawn->MeshComp->GetSocketTransform(TEXT("hand_r"), RTS_Component);
    Test->TestTrue(TEXT("The sequence evaluates distinct bone poses on different frames"),
        Anim.TargetSequence != nullptr && !LaterHand.Equals(Hand, 0.1));
    Match->LoadState(AtTwelve);
    SyncPose();
    Test->TestTrue(TEXT("Rollback restores frame twelve's world position and skeletal pose"),
        Pawn->GetActorLocation().Equals(Position, 0.01) && Anim.StateFrame == 12 &&
        Pawn->MeshComp->GetSocketTransform(TEXT("hand_r"), RTS_Component).Equals(Hand, 0.1));
    Test->TestTrue(TEXT("The baked curve advances the fighter"), AtTwelve.Fighters[0].Position.X > Setup.Fighters[0].Position.X);

    Setup.Fighters[0].Position.X = FFixed32::FromInt(270);
    Setup.Fighters[1].Position.X = FFixed32::FromInt(351);
    Match->LoadState(Setup);
    Match->SetDebugMovementInput({{Heavy, 0}, true});
    Step(1);
    Match->SetDebugMovementInput({{}, true});
    Step(16);
    const auto& State = Match->GetCurrentSnapshot();
    const FMovementConfig Config;
    Test->TestTrue(TEXT("Advancing root motion pushes the opponent and respects stage bounds"),
        State.Fighters[1].Position.X > Setup.Fighters[1].Position.X &&
        FMovementSolver::GetPushOverlap(State, Config) == FFixed32{} &&
        FStageCollisionSolver::ContainsCylinder(Match->GetBakedStage(), State.Fighters[1].Position.GetXY(), Config.PushRadius));

    FFighterSimState Previous = Setup.Fighters[0];
    FFighterSimState Current = Previous;
    Previous.FacingYaw = FFixed32::FromInt(170);
    Current.FacingYaw = FFixed32::FromInt(-170);
    Current.Position.X += FFixed32::FromInt(20);
    Pawn->SyncFromSimulation(Previous, Current, 0.5f);
    Test->TestTrue(TEXT("Subframe interpolation moves halfway and wraps yaw over the shortest arc"),
        FMath::IsNearlyEqual(Pawn->GetActorLocation().X, Previous.Position.X.ToFloat() + 10.0, 0.01) &&
        FMath::IsNearlyEqual(FMath::Abs(Pawn->GetActorRotation().Yaw), 180.0, 0.01));
    Current.Position.X += FFixed32::FromInt(160);
    Pawn->SyncFromSimulation(Previous, Current, 0.5f);
    Test->TestTrue(TEXT("Reset-sized movement snaps to the new position"),
        Pawn->GetActorLocation().Equals(Current.Position.ToFVector(), 0.01));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSystem11AnimationTest, "BackyardBeatdown.System11.FrameLockedAnimation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSystem11AnimationTest::RunTest(const FString&)
{
    auto* Mesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/BackyardFighters/Bubba2/SK_Bubba2.SK_Bubba2"));
    auto* Advancing = LoadObject<UAnimSequence>(nullptr,
        TEXT("/Game/Maps/CombatTest/Presentation/AS_Bubba2_AdvancingHeavy.AS_Bubba2_AdvancingHeavy"));
    if (!TestNotNull(TEXT("Local Bubba2 mesh"), Mesh) || !TestNotNull(TEXT("Local advancing animation"), Advancing))
    {
        return false;
    }
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (!TestNotNull(TEXT("Transient PIE map"), World)) { return false; }
    World->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
    auto* Match = World->SpawnActor<AFightingMatchManager>();
    auto* Pawn = World->SpawnActor<AFightingCharacterPawn>();
    Pawn->MatchManager = Match;
    Pawn->MeshComp->SetSkeletalMeshAsset(Mesh);
    Match->FighterOneMoveset = MakeTestFighterMoveset(Match, true, true);
    auto* Heavy = Match->FighterOneMoveset->Moves[7].Get();
    Heavy->AnimSequence = Advancing;
    const auto* Authored = LoadObject<UMoveDataAsset>(nullptr, TEXT("/Game/Maps/CombatTest/Moves/M_PowerCrush_f12.M_PowerCrush_f12"));
    if (!TestNotNull(TEXT("Authored root-motion move"), Authored)) { return false; }
    Heavy->RootMotionYawOffset = Authored->RootMotionYawOffset;
    if (!TestTrue(TEXT("The real animation bakes into sixty-Hz frame samples"),
        UFighterAnimBaker::BakeMoveRootMotion(Heavy) && Heavy->BakedRootMotionDeltas.Num() == FMath::CeilToInt(Advancing->GetPlayLength() * 60.0)))
    {
        return false;
    }
    auto* Stage = NewObject<UStageDataAsset>(Match);
    Stage->PolygonVertices = {{-400, -300}, {400, -300}, {400, 300}, {-400, 300}};
    Stage->SegmentProperties.Init(EWallProperty::Standard, 4);
    Match->StageDataAsset = Stage;
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FVerifySystem11PIE(this, FPlatformTime::Seconds() + 30));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
