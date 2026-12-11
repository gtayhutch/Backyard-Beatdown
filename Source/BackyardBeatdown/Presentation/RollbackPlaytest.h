#pragma once

#include "CombatPresentationBus.h"
#include "../SimCore/Netcode/LoopbackRollbackTransport.h"
#include "../SimCore/Netcode/RollbackSession.h"
#include "UObject/WeakObjectPtrTemplates.h"

class AFightingMatchManager;

struct FRollbackStressResult
{
    int32 VerifiedFrames = 0;
    int32 MismatchFrames = 0;
    int32 TotalRollbacks = 0;
    int32 MaxDepth = 0;
    int32 ReportedDesyncs = 0;
    int32 CheckpointsCompared = 0;
    int32 DesyncLogsWritten = 0;
};

class FRollbackPlaytest
{
public:
    FRollbackPlaytest(AFightingMatchManager& First, AFightingMatchManager& Second);
    void Tick(const FFrameInputPair& Inputs);
    void CaptureFeedback(const AFightingMatchManager& Match, const FMatchStateSnapshot& Previous);
    FString GetNetworkStats() const;
    const FMatchStateSnapshot* GetConfirmedSnapshot() const
    {
        const int32 Confirmed = FirstSession.GetConfirmedFrame();
        return Confirmed >= 0 ? FirstSession.GetWitnessState(Confirmed) : nullptr;
    }
    static AFightingMatchManager* SpawnPeer(const AFightingMatchManager& Source);
    static FRollbackStressResult RunStressTest(const AFightingMatchManager& Source, int32 FrameCount, bool bInjectDesync = false);

private:
    void ReportDesync(int32 Side, int32 Frame, uint32 LocalChecksum, uint32 RemoteChecksum);
    static uint16 ScriptedInput(const FRollbackSession& Session, const AFightingMatchManager& Match, int32 Side);

    TWeakObjectPtr<AFightingMatchManager> FirstMatch;
    TWeakObjectPtr<AFightingMatchManager> SecondMatch;
    FLoopbackRollbackTransport FirstLink;
    FLoopbackRollbackTransport SecondLink;
    FRollbackSession FirstSession;
    FRollbackSession SecondSession;
    FCombatPresentationBus FeedbackHistory[FRollbackSession::StateCapacity];
    int32 LastFeedbackFrame = -1;
    int32 InitialSimulationFrame = 0;
    int32 DesyncLogsWritten = 0;
};
