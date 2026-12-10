#pragma once

#include "IRollbackTransport.h"
#include "../Types/SimTypes.h"
#include "Templates/Function.h"
#include "Templates/UniquePtr.h"

struct FRollbackStats
{
    int32 TotalRollbacks = 0;
    int32 LastRollbackDepth = 0;
    int32 MaxRollbackDepth = 0;
    int32 PredictionStalls = 0;
    int32 TimeSyncStalls = 0;
    int32 DesyncCount = 0;
    int32 ChecksumsCompared = 0;
    double SmoothedRttMs = 0;
};

struct FRollbackSimCallbacks
{
    TFunction<void(FMatchStateSnapshot&)> SaveState;
    TFunction<void(const FMatchStateSnapshot&)> LoadState;
    TFunction<void(const FFrameInputPair&, bool)> StepSimulation;
};

class BACKYARDBEATDOWN_API FRollbackSession
{
public:
    static constexpr int32 MaxRollbackFrames = 10;
    static constexpr int32 StateCapacity = 16;
    static constexpr int32 HistoryCapacity = 128;

    FRollbackSession(IRollbackTransport& InTransport, FRollbackSimCallbacks InSimulation, int32 InLocalSide,
        int32 InInputDelay = 2, bool bStoreWitnessStates = false);

    bool TickRollbackFrame(uint16 RawLocalInput, bool bAdvance = true);
    int32 GetCurrentFrame() const { return CurrentFrame; }
    int32 GetConfirmedFrame() const { return ConfirmedFrame; }
    int32 GetRemoteFrame() const { return RemoteFrame; }
    int32 GetLocalInputDelay() const { return InputDelay; }
    const FRollbackStats& GetStats() const { return Stats; }
    bool GetConfirmedChecksum(int32 Frame, uint32& OutChecksum) const;
    const FMatchStateSnapshot* GetWitnessState(int32 Frame) const;

    TFunction<void(int32 Frame, uint32 LocalChecksum, uint32 RemoteChecksum)> OnDesyncDetected;

private:
    struct FInputEntry
    {
        int32 Frame = -1;
        uint16 Mask = 0;
        bool bConfirmed = false;
        double FirstSentAt = -1;
    };
    struct FChecksumEntry
    {
        int32 Frame = -1;
        uint32 Value = 0;
        bool bCompared = false;
    };

    void PollPackets(int32& FirstMispredictedFrame);
    void SendInputs();
    void StepFrame(int32 Frame, uint16 PriorRemoteInput, bool bReplay);
    void ReplayFrom(int32 Frame);
    void ConfirmFrames();
    bool ShouldTimeSyncStall();
    uint16 RemoteInputAt(int32 Frame) const;

    IRollbackTransport& Transport;
    FRollbackSimCallbacks Simulation;
    FMatchStateSnapshot StateHistory[StateCapacity]{};
    TUniquePtr<FMatchStateSnapshot[]> WitnessStates;
    FInputEntry LocalInputs[HistoryCapacity]{};
    FInputEntry RemoteInputs[HistoryCapacity]{};
    FChecksumEntry Checksums[HistoryCapacity]{};
    FChecksumEntry PeerChecksums[HistoryCapacity]{};
    int32 FrameAdvantage[16]{};
    FRollbackStats Stats{};
    int32 LocalSide = 0;
    int32 InputDelay = 2;
    int32 CurrentFrame = 0;
    int32 RemoteFrame = -1;
    int32 RemoteFrontier = -1;
    int32 PeerAckFrame = -1;
    int32 PeerFrameAdvantage = 0;
    int32 ConfirmedFrame = -1;
    int32 LatestLocalFrame = -1;
    int32 AdvantageCount = 0;
    int32 AdvantageIndex = 0;
    int32 TimeSyncCooldown = 0;
    bool bSendGapRecovery = false;
};
