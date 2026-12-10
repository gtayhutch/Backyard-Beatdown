#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "../Data/StageDataAsset.h"
#include "../Presentation/FightingMatchManager.h"

#include "Algo/Reverse.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/PlatformTime.h"
#include "Tests/AutomationEditorCommon.h"

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FVerifySystem03PIE, FAutomationTestBase*, Test, double, Deadline);

bool FVerifySystem03PIE::Update()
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

    const FBakedStage& Stage = Manager->GetBakedStage();
    if (!Test->TestEqual(TEXT("The match manager baked the assigned stage once on begin play"), Stage.WallCount, 8))
    {
        return true;
    }
    const FMovementConfig Config;
    const FFixed32 Radius = Config.PushRadius;
    const uint16 Forward = static_cast<uint16>(EMovementInput::Forward);
    const uint16 Back = static_cast<uint16>(EMovementInput::Back);
    const uint16 Jump = static_cast<uint16>(EMovementInput::Jump);
    const auto& State = Manager->GetCurrentSnapshot();
    const auto& P1 = State.Fighters[0].Position;
    const auto& P2 = State.Fighters[1].Position;
    FMatchStateSnapshot Spawns{};
    Manager->SaveState(Spawns);
    const auto PlaceFighters = [&Manager, &Spawns](const FFixedVec2& Pos1, const FFixedVec2& Pos2)
    {
        FMatchStateSnapshot Setup = Spawns;
        Setup.Fighters[0].Position.SetXY(Pos1);
        Setup.Fighters[1].Position.SetXY(Pos2);
        Manager->LoadState(Setup);
    };
    const auto InBoundsAndSeparated = [&State, &Stage, &Config, &P1, &P2]()
    {
        return FStageCollisionSolver::ContainsCylinder(Stage, P1.GetXY(), Config.PushRadius, State.BrokenWallMask) &&
            FStageCollisionSolver::ContainsCylinder(Stage, P2.GetXY(), Config.PushRadius, State.BrokenWallMask) &&
            FMovementSolver::GetPushOverlap(State, Config) == FFixed32{};
    };

    for (int32 Index = 0; Index < Stage.WallCount; ++Index)
    {
        const FBakedWallSegment& Wall = Stage.Walls[Index];
        const FFixedVec2 Mid = (Wall.Start + Wall.End) * FFixed32::FromRaw(500);
        const FFixedVec2 Normal = Wall.InwardNormal;
        PlaceFighters(Mid + Normal * FFixed32::FromInt(90), Mid + Normal * FFixed32::FromInt(220));
        bool bAllValid = true;
        for (int32 Frame = 0; Frame < 45; ++Frame)
        {
            Manager->StepSimulation({{Back, 0}}, false);
            bAllValid &= InBoundsAndSeparated();
        }
        const FFixed32 Distance = FStageCollisionSolver::GetSignedWallDistance(Wall, P1.GetXY());
        Test->TestTrue(FString::Printf(TEXT("Wall %d clamps a walking cylinder at its radius"), Index),
            bAllValid && Distance >= Radius && Distance - Radius <= FFixed32::FromRaw(15));

        const FFixedVec2 Outward = Wall.Start.GetNormalizedSafe();
        PlaceFighters(Wall.Start - Outward * FFixed32::FromInt(90), Wall.Start - Outward * FFixed32::FromInt(220));
        bAllValid = true;
        for (int32 Frame = 0; Frame < 55; ++Frame)
        {
            Manager->StepSimulation({{Back, 0}}, false);
            bAllValid &= InBoundsAndSeparated();
        }
        const int32 Prev = (Index + Stage.WallCount - 1) % Stage.WallCount;
        Test->TestTrue(FString::Printf(TEXT("Corner %d keeps the cylinder inside both adjacent walls (valid %d, walls %d and %d)"),
            Index, bAllValid, FStageCollisionSolver::GetSignedWallDistance(Wall, P1.GetXY()).GetRawValue(),
            FStageCollisionSolver::GetSignedWallDistance(Stage.Walls[Prev], P1.GetXY()).GetRawValue()),
            bAllValid &&
            FStageCollisionSolver::GetSignedWallDistance(Wall, P1.GetXY()) <= Radius + FFixed32::FromRaw(30) &&
            FStageCollisionSolver::GetSignedWallDistance(Stage.Walls[Prev], P1.GetXY()) <= Radius + FFixed32::FromRaw(30));

        PlaceFighters(Mid + Normal * FFixed32::FromInt(210), Mid + Normal * FFixed32::FromInt(56));
        bAllValid = true;
        for (int32 Frame = 0; Frame < 90; ++Frame)
        {
            Manager->StepSimulation({{Forward, 0}}, false);
            bAllValid &= InBoundsAndSeparated();
        }
        const FFixedVec2 PinnedPosition = P2.GetXY();
        const FFixedVec2 ContactPosition = P1.GetXY();
        bool bStable = true;
        for (int32 Frame = 0; Frame < 60; ++Frame)
        {
            Manager->StepSimulation({{Forward, 0}}, false);
            bStable &= InBoundsAndSeparated() && (P2.GetXY() - PinnedPosition).Length() <= FFixed32::FromRaw(30) &&
                (P1.GetXY() - ContactPosition).Length() <= FFixed32::FromRaw(30);
        }
        Test->TestTrue(FString::Printf(TEXT("Wall %d transfers a pinned fighter's separation stably (valid %d, stable %d, drift %d/%d, wall %d, spacing %d)"),
            Index, bAllValid, bStable, (P1.GetXY() - ContactPosition).Length().GetRawValue(),
            (P2.GetXY() - PinnedPosition).Length().GetRawValue(),
            FStageCollisionSolver::GetSignedWallDistance(Wall, P2.GetXY()).GetRawValue(), (P2.GetXY() - P1.GetXY()).Length().GetRawValue()),
            bAllValid && bStable &&
            FStageCollisionSolver::GetSignedWallDistance(Wall, P2.GetXY()) <= Radius + FFixed32::FromRaw(15) &&
            (P2.GetXY() - P1.GetXY()).Length() <= Radius * FFixed32::FromInt(2) + FFixed32::FromRaw(30));

        PlaceFighters(Wall.Start - Outward * FFixed32::FromInt(200), Wall.Start - Outward * FFixed32::FromInt(60));
        bAllValid = true;
        for (int32 Frame = 0; Frame < 120; ++Frame)
        {
            Manager->StepSimulation({{Forward, 0}}, false);
            bAllValid &= InBoundsAndSeparated();
        }
        Test->TestTrue(FString::Printf(TEXT("Corner %d transfers a pinned fighter's separation across both walls"), Index),
            bAllValid && (P2.GetXY() - P1.GetXY()).Length() <= Radius * FFixed32::FromInt(2) + FFixed32::FromRaw(30) &&
            FStageCollisionSolver::GetSignedWallDistance(Wall, P2.GetXY()) <= Radius + FFixed32::FromRaw(30) &&
            FStageCollisionSolver::GetSignedWallDistance(Stage.Walls[Prev], P2.GetXY()) <= Radius + FFixed32::FromRaw(30));
    }

    const FBakedWallSegment& Wall = Stage.Walls[0];
    const FFixedVec2 Mid = (Wall.Start + Wall.End) * FFixed32::FromRaw(500);
    const FFixedVec2 IntoWall = -Wall.InwardNormal;
    const FFixedVec2 EdgeDir = (Wall.End - Wall.Start).GetNormalizedSafe();
    PlaceFighters(Mid + Wall.InwardNormal * FFixed32::FromInt(42), Mid + Wall.InwardNormal * FFixed32::FromInt(170) +
        EdgeDir * FFixed32::FromInt(120));
    bool bSlideValid = true;
    for (int32 Frame = 0; Frame < 35; ++Frame)
    {
        Manager->StepSimulation({{Back, 0}}, false);
        bSlideValid &= InBoundsAndSeparated();
    }
    Test->TestTrue(TEXT("A glancing walk slides along a solid edge"),
        bSlideValid && (P1.GetXY() - Mid).Dot(EdgeDir) < FFixed32::FromInt(-25) &&
        FStageCollisionSolver::GetSignedWallDistance(Wall, P1.GetXY()) <= Radius + FFixed32::FromRaw(15));

    const FFixedVec2 NearWall = Mid - IntoWall * Radius;
    const auto Query = [&Stage, &NearWall, Radius](const FFixedVec2& Direction, uint16 Mask = 0)
    {
        return FStageCollisionSolver::QueryWallProximity(Stage, NearWall, Direction, Radius, Mask);
    };
    const FWallProximityResult HeadOn = Query(IntoWall);
    Test->TestTrue(TEXT("A head-on impact selects the nearest breakable wall and splats"),
        HeadOn.bNearWall && HeadOn.SegmentIndex == 0 && HeadOn.ImpactType == EWallImpactType::FlushWallSplat &&
        HeadOn.Property == EWallProperty::BreakableWall && HeadOn.WallInwardNormal == Wall.InwardNormal);
    Test->TestTrue(TEXT("A 60 degree impact slides"),
        Query(IntoWall.RotateByDegrees(FFixed32::FromInt(60))).ImpactType == EWallImpactType::ObliqueWallSlide);
    Test->TestTrue(TEXT("Moving away, parallel, or remaining stationary produces no wall hit"),
        Query(-IntoWall).ImpactType == EWallImpactType::None &&
        Query(EdgeDir).ImpactType == EWallImpactType::None && Query({}).ImpactType == EWallImpactType::None);

    FFightingSimulation Replay;
    Replay.InitializeStage(Stage);
    FMatchStateSnapshot BeforeBreak = Spawns;
    BeforeBreak.Fighters[0].Position.SetXY(Mid + Wall.InwardNormal * FFixed32::FromInt(42));
    BeforeBreak.Fighters[1].Position.SetXY(Mid + Wall.InwardNormal * FFixed32::FromInt(220));
    Replay.LoadState(BeforeBreak);
    const uint32 OriginalHash = ComputeSnapshotChecksum(BeforeBreak);
    auto RunBreak = [&Replay, &Stage, Back](bool bResimulating)
    {
        FMatchStateSnapshot Marked{};
        const bool bBroken = Replay.TryTriggerWallBreak(0) && Replay.TryTriggerWallBreak(4);
        Replay.SaveState(Marked);
        const bool bFloorMarked = FStageCollisionSolver::TryTriggerFloorBreak(Marked, Stage);
        Replay.LoadState(Marked);
        for (int32 Frame = 0; Frame < 90; ++Frame)
        {
            Replay.StepSimulation({{Back, 0}}, bResimulating);
        }
        return bBroken && bFloorMarked;
    };
    Test->TestFalse(TEXT("Standard walls reject break requests"), Replay.TryTriggerWallBreak(1));
    Test->TestFalse(TEXT("Invalid wall indices reject break requests"), Replay.TryTriggerWallBreak(16));
    Test->TestTrue(TEXT("Breakable wall, balcony, and floor hooks mark snapshot state"), RunBreak(false));
    const auto& Broken = Replay.GetCurrentSnapshot();
    Test->TestTrue(TEXT("The opened wall is ignored by clamping and near-wall queries"),
        Broken.BrokenWallMask == 0x11 && Broken.FloorBreakCount == 1 &&
        FStageCollisionSolver::GetSignedWallDistance(Wall, Broken.Fighters[0].Position.GetXY()) < FFixed32{} &&
        !Query(IntoWall, Broken.BrokenWallMask).bNearWall && !Replay.TryTriggerWallBreak(0));
    const uint32 BrokenHash = ComputeSnapshotChecksum(Broken);
    Replay.LoadState(BeforeBreak);
    Test->TestTrue(TEXT("Loading the earlier snapshot restores both walls and the floor count"),
        Broken.BrokenWallMask == 0 && Broken.FloorBreakCount == 0 && ComputeSnapshotChecksum(Broken) == OriginalHash);
    Test->TestTrue(TEXT("Wall and floor break flags replay byte-identically"),
        RunBreak(true) && ComputeSnapshotChecksum(Broken) == BrokenHash);

    UStageDataAsset* Alternate = NewObject<UStageDataAsset>();
    FBakedStage AlternateStage;
    Alternate->bIsInfiniteStage = true;
    Alternate->FloorZ = 65.0f;
    Test->TestTrue(TEXT("Infinite stages bake without wall vertices"), Alternate->Bake(AlternateStage));
    Replay.InitializeStage(AlternateStage);
    Test->TestTrue(TEXT("The assigned floor supplies the initial height"),
        Broken.Fighters[0].Position.Z == FFixed32::FromInt(65));
    Replay.StepSimulation({{Jump, 0}}, false);
    for (int32 Frame = 0; Frame < 80; ++Frame)
    {
        Replay.StepSimulation({{0, 0}}, false);
    }
    Test->TestTrue(TEXT("The fixed-point jump lands on the raised floor"),
        Broken.Fighters[0].Position.Z == FFixed32::FromInt(65) && Broken.Fighters[0].Velocity.Z == FFixed32{});
    Test->TestFalse(TEXT("Infinite stages find no walls"),
        FStageCollisionSolver::QueryWallProximity(AlternateStage, {}, IntoWall, Radius).bNearWall);
    Alternate->bIsInfiniteStage = false;
    Alternate->PolygonVertices = {{-400.0, -300.0}, {400.0, -300.0}, {400.0, 300.0}, {-400.0, 300.0}};
    Alternate->SegmentProperties.Init(EWallProperty::HardWall, 4);
    Test->TestTrue(TEXT("Rectangular hard-walled stages bake"), Alternate->Bake(AlternateStage) && AlternateStage.WallCount == 4);
    Algo::Reverse(Alternate->PolygonVertices);
    Test->AddExpectedError(TEXT("strictly convex counter-clockwise"), EAutomationExpectedErrorFlags::Contains, 2);
    Test->TestFalse(TEXT("Clockwise geometry fails baking"), Alternate->Bake(AlternateStage));
    Alternate->PolygonVertices = {{-400.0, -300.0}, {0.0, 20.0}, {400.0, -300.0}, {400.0, 300.0}, {-400.0, 300.0}};
    Alternate->SegmentProperties.Add(EWallProperty::Standard);
    Test->TestFalse(TEXT("Concave geometry fails baking without replacing the prior result"),
        Alternate->Bake(AlternateStage) || AlternateStage.WallCount != 4);
    Alternate->PolygonVertices = {{0.0, -220.0}, {1600.0, 0.0}, {0.0, 220.0}};
    Alternate->SegmentProperties.Init(EWallProperty::Standard, 3);
    Alternate->P1SpawnXY = {200.0, 0.0};
    Alternate->P2SpawnXY = {450.0, 0.0};
    Test->TestTrue(TEXT("An arena with an acute corner bakes"), Alternate->Bake(AlternateStage));
    FMatchStateSnapshot InAcuteCorner = Spawns;
    InAcuteCorner.Fighters[0].Position.SetXY({FFixed32::FromInt(2500), FFixed32::FromInt(40)});
    FStageCollisionSolver::ResolveStageBounds(InAcuteCorner, AlternateStage, Radius);
    Test->TestTrue(TEXT("An acute corner resolves inside every boundary"),
        FStageCollisionSolver::ContainsCylinder(AlternateStage, InAcuteCorner.Fighters[0].Position.GetXY(), Radius));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSystem03StageTest, "BackyardBeatdown.System03.StageGeometry",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSystem03StageTest::RunTest(const FString& Parameters)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (!TestNotNull(TEXT("Transient test map"), World))
    {
        return false;
    }
    World->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
    AFightingMatchManager* Manager = World->SpawnActor<AFightingMatchManager>();
    if (!TestNotNull(TEXT("Fighting match manager"), Manager))
    {
        return false;
    }
    UStageDataAsset* Asset = NewObject<UStageDataAsset>(Manager);
    for (int32 Index = 0; Index < 8; ++Index)
    {
        const double Angle = Index * UE_PI / 4.0;
        Asset->PolygonVertices.Emplace(FMath::Cos(Angle) * 900.0, FMath::Sin(Angle) * 900.0);
    }
    Asset->SegmentProperties.Init(EWallProperty::Standard, 8);
    Asset->SegmentProperties[0] = EWallProperty::BreakableWall;
    Asset->SegmentProperties[4] = EWallProperty::BalconyBreak;
    Asset->bHasBreakableFloor = true;
    Manager->StageDataAsset = Asset;
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FVerifySystem03PIE(this, FPlatformTime::Seconds() + 30));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}

#endif
