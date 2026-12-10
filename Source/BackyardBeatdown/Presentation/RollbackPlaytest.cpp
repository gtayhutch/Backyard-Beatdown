#include "RollbackPlaytest.h"
#include "FightingMatchManager.h"
#include "../Data/MoveDataAsset.h"
#include "../Data/StageDataAsset.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY_STATIC(LogRollbackPlaytest, Log, All);

namespace
{
    FRollbackSimCallbacks BindSimulation(AFightingMatchManager& Match)
    {
        return {
            [&Match](FMatchStateSnapshot& Snapshot) { Match.SaveState(Snapshot); },
            [&Match](const FMatchStateSnapshot& Snapshot) { Match.LoadRollbackState(Snapshot); },
            [&Match](const FFrameInputPair& Inputs, bool bReplay) { Match.StepSimulation(Inputs, bReplay); }
        };
    }

    template<typename FieldType>
    void AppendDiff(FString& Report, const TCHAR* Context, const TCHAR* Name, const FieldType& A, const FieldType& B)
    {
        if (FMemory::Memcmp(&A, &B, sizeof(FieldType)) == 0)
        {
            return;
        }
        Report.Appendf(TEXT("%s%s\n"), Context, Name);
        const uint8* Left = reinterpret_cast<const uint8*>(&A);
        const uint8* Right = reinterpret_cast<const uint8*>(&B);
        for (SIZE_T Offset = 0; Offset < sizeof(FieldType); ++Offset)
        {
            if (Left[Offset] != Right[Offset])
            {
                Report.Appendf(TEXT("  byte %llu: %02X vs %02X\n"), static_cast<uint64>(Offset), Left[Offset], Right[Offset]);
            }
        }
    }

    void AppendSnapshotDiff(FString& Report, const FMatchStateSnapshot& Local, const FMatchStateSnapshot& Peer)
    {
#define MATCH_DIFF(Field) AppendDiff(Report, TEXT(""), TEXT(#Field), Local.Field, Peer.Field)
        MATCH_DIFF(SimFrame);
        MATCH_DIFF(MatchTimerFrames);
        MATCH_DIFF(RngState);
        MATCH_DIFF(BrokenWallMask);
        MATCH_DIFF(FloorBreakCount);
        MATCH_DIFF(ActiveStageZone);
        MATCH_DIFF(CameraRightAxis);
        MATCH_DIFF(ThrowLock);
        MATCH_DIFF(GlobalHitstopFrames);
        MATCH_DIFF(MatchFlow);
#undef MATCH_DIFF
        for (int32 Side = 0; Side < 2; ++Side)
        {
            const FString Prefix = FString::Printf(TEXT("Fighters[%d]."), Side);
            const FFighterSimState& A = Local.Fighters[Side];
            const FFighterSimState& B = Peer.Fighters[Side];
#define FIGHTER_DIFF(Field) AppendDiff(Report, *Prefix, TEXT(#Field), A.Field, B.Field)
            FIGHTER_DIFF(Position);
            FIGHTER_DIFF(Velocity);
            FIGHTER_DIFF(FacingYaw);
            FIGHTER_DIFF(Health);
            FIGHTER_DIFF(MaxHealth);
            FIGHTER_DIFF(CurrentState);
            FIGHTER_DIFF(Reserved);
            FIGHTER_DIFF(StateFrame);
            FIGHTER_DIFF(MoveTimer);
            FIGHTER_DIFF(SavedForwardAxis);
            FIGHTER_DIFF(OrbitRadius);
            FIGHTER_DIFF(PreviousMovementInput);
            FIGHTER_DIFF(SpatialMove);
            FIGHTER_DIFF(OrbitSign);
            FIGHTER_DIFF(bLockFacingYaw);
            FIGHTER_DIFF(MovementReserved);
            FIGHTER_DIFF(InputBuffer);
            FIGHTER_DIFF(ActiveMoveID);
            FIGHTER_DIFF(QueuedStringMoveID);
            FIGHTER_DIFF(QueuedStringExecuteFrame);
            FIGHTER_DIFF(ActiveStanceID);
            FIGHTER_DIFF(StunRemainingFrames);
            FIGHTER_DIFF(WhileStandingTimer);
            FIGHTER_DIFF(ForwardRunFrames);
            FIGHTER_DIFF(LandedHitIDMask);
            FIGHTER_DIFF(bIsBackturned);
            FIGHTER_DIFF(FighterStateReserved);
            FIGHTER_DIFF(RecoverableHealth);
            FIGHTER_DIFF(HitPushVelocity);
            FIGHTER_DIFF(ComboState);
            FIGHTER_DIFF(ActiveThrowID);
            FIGHTER_DIFF(GroundOrientation);
            FIGHTER_DIFF(ActiveWakeupOption);
            FIGHTER_DIFF(bIsInvulnerableToStrikes);
            FIGHTER_DIFF(bIsInvulnerableToThrows);
            FIGHTER_DIFF(bImpactTechWindow);
            FIGHTER_DIFF(GroundReserved);
            FIGHTER_DIFF(GroundImpactTimer);
            FIGHTER_DIFF(ConsecutiveOTGHits);
            FIGHTER_DIFF(HitstopFrames);
            FIGHTER_DIFF(WakeupVelocity);
            FIGHTER_DIFF(HeatFramesRemaining);
            FIGHTER_DIFF(HeatDurationFrames);
            FIGHTER_DIFF(bInRage);
            FIGHTER_DIFF(bCanUseRageArt);
            FIGHTER_DIFF(bRageArtUsedThisRound);
            FIGHTER_DIFF(bInHeat);
            FIGHTER_DIFF(bHeatUsedThisRound);
            FIGHTER_DIFF(bUsingRageArt);
            FIGHTER_DIFF(HeatDashFrames);
            FIGHTER_DIFF(bHeatChordHeld);
            FIGHTER_DIFF(bHeatChordConsumed);
            FIGHTER_DIFF(bSuppressNeutralGuard);
            FIGHTER_DIFF(ResourceReserved);
            FIGHTER_DIFF(TrainingRecoveryFrames);
#undef FIGHTER_DIFF
        }
    }
}

FRollbackPlaytest::FRollbackPlaytest(AFightingMatchManager& First, AFightingMatchManager& Second)
    : FirstMatch(&First), SecondMatch(&Second),
      FirstSession(FirstLink, BindSimulation(First), 0, 2, true), SecondSession(SecondLink, BindSimulation(Second), 1, 2, true),
      InitialSimulationFrame(First.GetCurrentSnapshot().SimFrame)
{
    FLoopbackRollbackTransport::Connect(FirstLink, SecondLink);
    FirstSession.OnDesyncDetected = [this](int32 Frame, uint32 Local, uint32 Remote) { ReportDesync(0, Frame, Local, Remote); };
    SecondSession.OnDesyncDetected = [this](int32 Frame, uint32 Local, uint32 Remote) { ReportDesync(1, Frame, Local, Remote); };
}

AFightingMatchManager* FRollbackPlaytest::SpawnPeer(const AFightingMatchManager& Source)
{
    AFightingMatchManager* Peer = Source.GetWorld()->SpawnActorDeferred<AFightingMatchManager>(
        AFightingMatchManager::StaticClass(), FTransform::Identity);
    if (Peer)
    {
        Peer->bIsRollbackPeer = true;
        Peer->StageDataAsset = Source.StageDataAsset;
        Peer->FighterOneMoveset = Source.FighterOneMoveset;
        Peer->FighterTwoMoveset = Source.FighterTwoMoveset;
        Peer->bEnableMatchFlow = true;
        Peer->FinishSpawning(FTransform::Identity);
    }
    return Peer;
}

uint16 FRollbackPlaytest::ScriptedInput(const FRollbackSession& Session, const AFightingMatchManager& Match, int32 Side)
{
    const FMatchStateSnapshot& State = Match.GetCurrentSnapshot();
    const FFighterSimState& Fighter = State.Fighters[Side];
    const FFighterSimState& Opponent = State.Fighters[1 - Side];
    const FFixedVec2 Axis = Opponent.Position.GetXY() - Fighter.Position.GetXY();
    const bool bLeft = FInputRingBuffer::IsOnLeftSide(Axis, State.CameraRightAxis);
    const uint16 Forward = InputBit(bLeft ? EInputBit::Right : EInputBit::Left);
    const uint16 Back = InputBit(bLeft ? EInputBit::Left : EInputBit::Right);
    const uint16 Down = InputBit(EInputBit::Down), Up = InputBit(EInputBit::Up);
    const uint16 One = InputBit(EInputBit::LP_1), Two = InputBit(EInputBit::RP_2);
    const uint16 Three = InputBit(EInputBit::LK_3), Four = InputBit(EInputBit::RK_4);
    const int32 Pattern = (Session.GetCurrentFrame() + Side * 19) % 168;
    if (State.ThrowLock.bActive && State.ThrowLock.AttackerIndex != Side && State.ThrowLock.LockFrame == 5)
    {
        return One | Two;
    }
    if (IsGrounded(Fighter.CurrentState))
    {
        return (Pattern % 5 == 0) ? Three : Up;
    }
    if (Axis.Length() > FFixed32::FromInt(124))
    {
        return Forward;
    }
    switch (Pattern)
    {
    case 2: return One;
    case 11: return Two;
    case 24: return Down | Four;
    case 38: return Up;
    case 51: return Down | Forward | Two;
    case 71: return Back | Four;
    case 95: return One | Three;
    case 118: return Forward | One | Two;
    case 139: return InputBit(EInputBit::Heat);
    case 155: return InputBit(EInputBit::Rage);
    default: return Pattern >= 58 && Pattern < 67 ? Back : 0;
    }
}

void FRollbackPlaytest::Tick(const FFrameInputPair& Inputs)
{
    if (!FirstMatch.IsValid() || !SecondMatch.IsValid())
    {
        return;
    }
    FirstLink.AdvanceClock(kFixedDeltaSeconds);
    SecondLink.AdvanceClock(kFixedDeltaSeconds);
    FirstSession.TickRollbackFrame(Inputs.PlayerInput[0]);
    SecondSession.TickRollbackFrame(Inputs.PlayerInput[1] ? Inputs.PlayerInput[1] : ScriptedInput(SecondSession, *SecondMatch.Get(), 1));
    while (LastFeedbackFrame < FirstSession.GetConfirmedFrame())
    {
        const int32 Frame = ++LastFeedbackFrame;
        FirstMatch->PresentationBus.Append(FeedbackHistory[Frame % FRollbackSession::StateCapacity]);
    }
}

void FRollbackPlaytest::CaptureFeedback(const AFightingMatchManager& Match, const FMatchStateSnapshot& Previous)
{
    const int32 Frame = Match.GetCurrentSnapshot().SimFrame - InitialSimulationFrame - 1;
    if (Frame > LastFeedbackFrame)
    {
        FCombatPresentationBus& Feedback = FeedbackHistory[Frame % FRollbackSession::StateCapacity];
        Feedback.Reset();
        Feedback.RecordFrame(Match, Previous, false);
    }
}

FString FRollbackPlaytest::GetNetworkStats() const
{
    const FRollbackStats& Stats = FirstSession.GetStats();
    const TCHAR* ChecksumStatus = Stats.DesyncCount ? TEXT("DESYNC") : Stats.ChecksumsCompared ? TEXT("SYNCED") : TEXT("WAITING");
    const double Rtt = Stats.SmoothedRttMs > 0 ? Stats.SmoothedRttMs : FirstLink.GetConfiguredRttMs();
    return FString::Printf(TEXT("LOOPBACK  |  RTT %.0f ms  |  DELAY %df  |  ROLLBACK %d/%df  |  LOSS %.1f%%  |  %s"),
        Rtt, FirstSession.GetLocalInputDelay(), Stats.LastRollbackDepth, Stats.MaxRollbackDepth,
        FirstLink.GetLossPercent(), ChecksumStatus);
}

void FRollbackPlaytest::ReportDesync(int32 Side, int32 Frame, uint32 LocalChecksum, uint32 RemoteChecksum)
{
    const FMatchStateSnapshot* Local = (Side == 0 ? FirstSession : SecondSession).GetWitnessState(Frame);
    const FMatchStateSnapshot* Peer = (Side == 0 ? SecondSession : FirstSession).GetWitnessState(Frame);
    FString Report = FString::Printf(TEXT("Peer %d, frame %d\nLocal checksum: %08X\nRemote checksum: %08X\n"),
        Side, Frame, LocalChecksum, RemoteChecksum);
    if (Local && Peer)
    {
        AppendSnapshotDiff(Report, *Local, *Peer);
    }
    else
    {
        Report += TEXT("A paired witness snapshot was unavailable for this checkpoint.\n");
    }
    const FString Directory = FPaths::ProjectLogDir();
    IFileManager::Get().MakeDirectory(*Directory, true);
    const FString File = Directory / FString::Printf(TEXT("Desync_%lld_Peer%d_Frame%d.txt"), FDateTime::UtcNow().GetTicks(), Side, Frame);
    if (FFileHelper::SaveStringToFile(Report, *File))
    {
        ++DesyncLogsWritten;
        UE_LOG(LogRollbackPlaytest, Display, TEXT("Rollback checksum mismatch. State diff saved to %s"), *File);
    }
    else
    {
        UE_LOG(LogRollbackPlaytest, Warning, TEXT("Could not write rollback desync report to %s"), *File);
    }
}

FRollbackStressResult FRollbackPlaytest::RunStressTest(const AFightingMatchManager& Source, int32 FrameCount, bool bInjectDesync)
{
    FRollbackStressResult Result;
    AFightingMatchManager* First = SpawnPeer(Source);
    AFightingMatchManager* Second = SpawnPeer(Source);
    if (First && Second)
    {
        FRollbackPlaytest Playtest(*First, *Second);
        if (bInjectDesync)
        {
            FMatchStateSnapshot Fault = Second->GetCurrentSnapshot();
            --Fault.Fighters[0].Health;
            Second->LoadRollbackState(Fault);
        }
        for (int32 TickIndex = 0; TickIndex < FrameCount * 4 + 120 && Result.VerifiedFrames < FrameCount; ++TickIndex)
        {
            Playtest.FirstLink.AdvanceClock(kFixedDeltaSeconds);
            Playtest.SecondLink.AdvanceClock(kFixedDeltaSeconds);
            Playtest.FirstSession.TickRollbackFrame(ScriptedInput(Playtest.FirstSession, *First, 0),
                Playtest.FirstSession.GetCurrentFrame() < FrameCount);
            Playtest.SecondSession.TickRollbackFrame(ScriptedInput(Playtest.SecondSession, *Second, 1),
                Playtest.SecondSession.GetCurrentFrame() < FrameCount);
            while (Result.VerifiedFrames < FrameCount)
            {
                uint32 A = 0, B = 0;
                if (!Playtest.FirstSession.GetConfirmedChecksum(Result.VerifiedFrames, A) ||
                    !Playtest.SecondSession.GetConfirmedChecksum(Result.VerifiedFrames, B))
                {
                    break;
                }
                Result.MismatchFrames += A != B;
                ++Result.VerifiedFrames;
            }
        }
        const FRollbackStats& A = Playtest.FirstSession.GetStats();
        const FRollbackStats& B = Playtest.SecondSession.GetStats();
        Result.TotalRollbacks = A.TotalRollbacks + B.TotalRollbacks;
        Result.MaxDepth = FMath::Max(A.MaxRollbackDepth, B.MaxRollbackDepth);
        Result.ReportedDesyncs = A.DesyncCount + B.DesyncCount;
        Result.CheckpointsCompared = A.ChecksumsCompared + B.ChecksumsCompared;
        Result.DesyncLogsWritten = Playtest.DesyncLogsWritten;
    }
    if (First) { First->Destroy(); }
    if (Second) { Second->Destroy(); }
    UE_LOG(LogRollbackPlaytest, Display,
        TEXT("Rollback stress: %d confirmed frames, %d mismatches, %d rollbacks, max depth %d, %d checkpoint comparisons, %d reported desyncs."),
        Result.VerifiedFrames, Result.MismatchFrames, Result.TotalRollbacks, Result.MaxDepth,
        Result.CheckpointsCompared, Result.ReportedDesyncs);
    return Result;
}
