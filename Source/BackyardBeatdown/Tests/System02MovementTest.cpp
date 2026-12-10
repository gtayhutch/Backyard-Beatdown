#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "../Presentation/FightingMatchManager.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/PlatformTime.h"
#include "Tests/AutomationEditorCommon.h"

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FVerifySystem02PIE, FAutomationTestBase*, Test, double, Deadline);

bool FVerifySystem02PIE::Update()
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
    const FFixed32 One = FFixed32::FromInt(1);
    const FFixedVec2 X{One, {}};
    const FFixedVec2 Y{{}, One};
    const FMovementConfig Config;
    FCombatAxisFrame Axes[2];
    FMatchStateSnapshot Start = FFightingSimulation{}.GetCurrentSnapshot();
    FCombatAxisSolver::UpdateAxes(Start, Axes);
    Test->TestTrue(TEXT("Facing-relative axes follow Unreal's +X forward, +Y right convention"),
        Axes[0].ForwardAxis == X && Axes[0].RightAxis == Y &&
        Axes[1].ForwardAxis == -X && Axes[1].RightAxis == -Y);
    Test->TestTrue(TEXT("The fighters spawn at -150 and +150 cm and face each other"),
        Start.Fighters[0].Position == FFixedVec3{FFixed32::FromInt(-150), {}, {}} &&
        Start.Fighters[1].Position == FFixedVec3{FFixed32::FromInt(150), {}, {}} &&
        Start.Fighters[0].FacingYaw == FFixed32{} && Start.Fighters[1].FacingYaw == FFixed32::FromInt(-180));
    Test->TestTrue(TEXT("Near-coincident centers retain their previous forward direction"),
        FCombatAxisSolver::BuildAxis({}, {FFixed32::FromRaw(9), {}}, Y).ForwardAxis == Y);
    const auto Step = [&Manager](uint16 Input, int32 Count = 1, bool bResimulating = false)
    {
        for (int32 Frame = 0; Frame < Count; ++Frame)
        {
            Manager->StepSimulation({{Input, 0}}, bResimulating);
        }
    };
    const auto& State = Manager->GetCurrentSnapshot();
    const auto& P1 = State.Fighters[0];
    const auto& P2 = State.Fighters[1];
    const uint16 Forward = static_cast<uint16>(EMovementInput::Forward);
    const uint16 Back = static_cast<uint16>(EMovementInput::Back);
    const uint16 Dash = static_cast<uint16>(EMovementInput::DashForward);
    const uint16 Backdash = static_cast<uint16>(EMovementInput::Backdash);
    const uint16 Crouch = static_cast<uint16>(EMovementInput::Crouch);
    const uint16 Left = static_cast<uint16>(EMovementInput::Left);
    const uint16 Right = static_cast<uint16>(EMovementInput::Right);
    const uint16 Jump = static_cast<uint16>(EMovementInput::Jump);

    Manager->LoadState(Start);
    Manager->SetDebugMovementInput({{Forward, 0}});
    Manager->Tick(static_cast<float>(kFixedDeltaSeconds));
    Manager->SetDebugMovementInput({});
    Test->TestTrue(TEXT("The temporary input setter drives the fixed-step tick"),
        P1.Position.X == Start.Fighters[0].Position.X + Config.WalkForwardSpeed);
    Step(Back);
    Test->TestTrue(TEXT("Back walk uses its own speed"), P1.Velocity.X == -Config.WalkBackSpeed);
    Step(Forward | Dash, 12);
    Test->TestTrue(TEXT("Forward dash lasts 12 frames"), P1.SpatialMove == ESpatialMove::DashForward && P1.MoveTimer == 12);
    Step(Forward);
    Test->TestTrue(TEXT("Holding forward transitions to running"),
        P1.SpatialMove == ESpatialMove::Running && P1.Velocity.X == Config.RunSpeed);
    Step(Backdash, 14);
    Test->TestTrue(TEXT("Backdash lasts 14 frames with a recovery tail"),
        P1.SpatialMove == ESpatialMove::Backdash && P1.MoveTimer == 14 && P1.Velocity.X == -Config.BackdashEndSpeed);
    Step(0);
    Step(Backdash);
    Step(Crouch, 3);
    Test->TestTrue(TEXT("Crouch cannot cancel the first four backdash frames"), P1.SpatialMove == ESpatialMove::Backdash);
    Step(Crouch);
    Test->TestTrue(TEXT("Frame five can cancel to crouch and clear velocity"),
        P1.SpatialMove == ESpatialMove::Crouch && P1.Velocity.GetXY() == FFixedVec2{});
    Step(Backdash, 4);
    Step(0);
    Step(Backdash);
    Test->TestTrue(TEXT("A fresh backdash can restart an existing backdash"),
        P1.SpatialMove == ESpatialMove::Backdash && P1.MoveTimer == 1 && P1.Velocity.X == -Config.BackdashPeakSpeed);

    Manager->LoadState(Start);
    bool bSeparatedThroughout = true;
    bool bSmoothPush = true;
    for (int32 Frame = 0; Frame < 110; ++Frame)
    {
        const FFixed32 OpponentBefore = P2.Position.X;
        Step(Forward);
        bSeparatedThroughout &= FMovementSolver::GetPushOverlap(State, Config) == FFixed32{};
        bSmoothPush &= P2.Position.X >= OpponentBefore && P2.Position.X - OpponentBefore <= Config.WalkForwardSpeed;
    }
    Test->TestTrue(TEXT("Head-on push never overlaps, reverses, or snaps"),
        bSeparatedThroughout && bSmoothPush && P2.Position.X > Start.Fighters[1].Position.X);

    FMatchStateSnapshot BeforeStep{};
    Manager->SaveState(BeforeStep);
    const FFixed32 StartYaw = P1.FacingYaw;
    const FFixed32 StartRadius = (P2.Position.GetXY() - P1.Position.GetXY()).Length();
    Step(Left);
    Test->TestTrue(TEXT("Left sidestep follows negative right"), P1.Position.Y < FFixed32{});
    Manager->LoadState(BeforeStep);
    Step(Right, 14);
    Test->TestTrue(TEXT("Right sidestep moves toward +Y and locks facing for its impulse"),
        P1.Position.Y > FFixed32{} && P1.FacingYaw == StartYaw && P1.SpatialMove == ESpatialMove::Sidestep);
    bool bOrbitMaintained = true;
    for (int32 Frame = 0; Frame < 120; ++Frame)
    {
        Step(Right);
        const FFixed32 Radius = (P2.Position.GetXY() - P1.Position.GetXY()).Length();
        bOrbitMaintained &= FFixed32::Abs(Radius - StartRadius) <= FFixed32::FromRaw(4) &&
            FMovementSolver::GetPushOverlap(State, Config) == FFixed32{};
    }
    const FFixedVec2 Bearing = P1.Position.GetXY() - P2.Position.GetXY();
    Test->TestTrue(TEXT("Sidewalk circles for 120 frames at combat distance"),
        bOrbitMaintained && P1.SpatialMove == ESpatialMove::Sidewalk);
    Test->TestTrue(TEXT("The stationary fighter continuously tracks the orbit"),
        P2.Position == BeforeStep.Fighters[1].Position && P2.FacingYaw != BeforeStep.Fighters[1].FacingYaw &&
        P2.FacingYaw == FFixedTrig::Atan2(Bearing.Y, Bearing.X));
    const uint32 OrbitHash = ComputeSnapshotChecksum(State);
    Manager->LoadState(BeforeStep);
    Step(Right, 134, true);
    Test->TestEqual(TEXT("Close-contact orbit replays byte-identically"), ComputeSnapshotChecksum(State), OrbitHash);

    FMatchStateSnapshot BeforeJump = Start;
    BeforeJump.Fighters[0].Position.X = FFixed32::FromInt(-129);
    BeforeJump.Fighters[1].Position.X = {};
    Manager->LoadState(BeforeJump);
    Step(Jump | Forward);
    bool bCrossedOverhead = false;
    bool bJumpSeparated = true;
    for (int32 Frame = 1; Frame < 75; ++Frame)
    {
        Step(0);
        bCrossedOverhead |= P1.Position.X > P2.Position.X && P1.Position.Z >= Config.PushHeight;
        bJumpSeparated &= FMovementSolver::GetPushOverlap(State, Config) == FFixed32{};
    }
    Test->TestTrue(TEXT("Jump crosses above the other cylinder, then lands at rest on the floor"),
        bCrossedOverhead && bJumpSeparated && P1.Position.Z == Config.FloorZ && P1.Velocity.Z == FFixed32{});
    Test->TestTrue(TEXT("System 01 replay still passes"), Manager->RunSystem01DeterminismTest());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSystem02MovementTest, "BackyardBeatdown.System02.Movement",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSystem02MovementTest::RunTest(const FString& Parameters)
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
    ADD_LATENT_AUTOMATION_COMMAND(FVerifySystem02PIE(this, FPlatformTime::Seconds() + 30));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
