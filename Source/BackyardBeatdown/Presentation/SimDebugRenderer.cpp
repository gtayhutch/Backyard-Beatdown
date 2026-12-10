#include "SimDebugRenderer.h"
#include "FightingMatchManager.h"
#include "../SimCore/Combat/CombatCollisionSolver.h"
#include "DrawDebugHelpers.h"

void USimDebugRenderer::Draw(const AFightingMatchManager& Match) const
{
    DrawCombat(Match);
    DrawStage(Match);
    const FMatchStateSnapshot& State = Match.GetCurrentSnapshot();
    const FMovementConfig& Config = Match.GetMovementConfig();
    const FVector First = State.Fighters[0].Position.ToFVector();
    const FVector Second = State.Fighters[1].Position.ToFVector();
    const double GroundHeight = Match.GetBakedStage().FloorZ.ToFloat() + 2.0;
    DrawDebugDirectionalArrow(Match.GetWorld(), FVector(First.X, First.Y, GroundHeight),
        FVector(Second.X, Second.Y, GroundHeight), 14.0f, FColor::White, false, -1.0f, 0, 2.0f);
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const FFighterSimState& Fighter = State.Fighters[Side];
        const FVector Base = Fighter.Position.ToFVector();
        DrawDebugCylinder(Match.GetWorld(), Base, Base + FVector(0, 0, Config.PushHeight.ToFloat()),
            Config.PushRadius.ToFloat(), 20, FColor::Yellow, false, -1.0f, 0, 1.5f);
        if (Fighter.CurrentState == EFighterState::ThrowStartup)
        {
            if (const FBakedThrow* Throw = Match.GetBakedMoveset(Side).GetThrow(Fighter.ActiveThrowID))
            {
                DrawDebugSphere(Match.GetWorld(), Base, Throw->ThrowRange.ToFloat(), 20, FColor::Blue, false, -1.0f, 0, 1.5f);
            }
        }
    }
}

void USimDebugRenderer::DrawCombat(const AFightingMatchManager& Match) const
{
    const auto Draw = [&Match](const FSimCapsule& Capsule, FColor Color)
    {
        const FVector Start = Capsule.Start.ToFVector();
        const FVector End = Capsule.End.ToFVector();
        const FVector Delta = End - Start;
        const float Radius = Capsule.Radius.ToFloat();
        const FQuat Rotation = Delta.IsNearlyZero() ? FQuat::Identity :
            FQuat::FindBetweenNormals(FVector::UpVector, Delta.GetSafeNormal());
        DrawDebugCapsule(Match.GetWorld(), (Start + End) * 0.5, static_cast<float>(Delta.Size() * 0.5) + Radius,
            Radius, Rotation, Color, false, -1.0f, 0, 1.8f);
    };
    for (int32 Index = 0; Index < 2; ++Index)
    {
        const FFighterSimState& Fighter = Match.GetCurrentSnapshot().Fighters[Index];
        const FHurtboxProfile Hurt = FCombatCollisionSolver::GetHurtboxes(Fighter);
        for (int32 Volume = 0; Volume < Hurt.Count; ++Volume)
        {
            Draw(Hurt.Capsules[Volume], FColor::Green);
        }
        if (const FBakedMove* Move = Match.GetBakedMoveset(Index).GetMove(Fighter.ActiveMoveID))
        {
            for (const FHitboxDef& Hitbox : Move->Hitboxes)
            {
                if (Fighter.StateFrame >= Hitbox.ActiveStartFrame && Fighter.StateFrame <= Hitbox.ActiveEndFrame)
                {
                    Draw(FCombatCollisionSolver::ToWorld(Hitbox.LocalCapsule, Fighter), FColor::Red);
                }
            }
        }
    }
}

void USimDebugRenderer::DrawStage(const AFightingMatchManager& Match) const
{
    const FBakedStage& Stage = Match.GetBakedStage();
    if (Stage.bIsInfiniteStage)
    {
        return;
    }
    const FMatchStateSnapshot& State = Match.GetCurrentSnapshot();
    const double FloorZ = Stage.FloorZ.ToFloat();
    const FVector Height(0.0, 0.0, 250.0);
    for (int32 Index = 0; Index < Stage.WallCount; ++Index)
    {
        const FBakedWallSegment& Wall = Stage.Walls[Index];
        const bool bBroken = (State.BrokenWallMask & (1u << Index)) != 0;
        const FColor Color = bBroken ? FColor::Orange : FColor::Cyan;
        const FVector Start(Wall.Start.X.ToFloat(), Wall.Start.Y.ToFloat(), FloorZ);
        const FVector End(Wall.End.X.ToFloat(), Wall.End.Y.ToFloat(), FloorZ);
        const FVector Mid = (Start + End + Height) * 0.5;
        const FVector Normal(Wall.InwardNormal.X.ToFloat(), Wall.InwardNormal.Y.ToFloat(), 0.0);
        DrawDebugLine(Match.GetWorld(), Start, End, Color, false, -1.0f, 0, 2.0f);
        DrawDebugLine(Match.GetWorld(), Start + Height, End + Height, Color, false, -1.0f, 0, 2.0f);
        DrawDebugLine(Match.GetWorld(), Start, Start + Height, Color, false, -1.0f, 0, 2.0f);
        DrawDebugDirectionalArrow(Match.GetWorld(), Mid, Mid + Normal * 65.0, 12.0f, Color, false, -1.0f, 0, 2.0f);
    }

}
