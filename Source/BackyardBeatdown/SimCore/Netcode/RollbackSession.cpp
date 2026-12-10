#include "RollbackSession.h"
#include "Math/UnrealMathUtility.h"

FRollbackSession::FRollbackSession(IRollbackTransport& InTransport, FRollbackSimCallbacks InSimulation, int32 InLocalSide,
    int32 InInputDelay, bool bStoreWitnessStates)
    : Transport(InTransport), Simulation(MoveTemp(InSimulation)),
      LocalSide(FMath::Clamp(InLocalSide, 0, 1)), InputDelay(FMath::Clamp(InInputDelay, 0, 3))
{
    if (bStoreWitnessStates)
    {
        WitnessStates = MakeUnique<FMatchStateSnapshot[]>(HistoryCapacity);
    }
    for (int32 Frame = 0; Frame < InputDelay; ++Frame)
    {
        LocalInputs[Frame] = {Frame, 0, true};
        LatestLocalFrame = Frame;
    }
}

uint16 FRollbackSession::RemoteInputAt(int32 Frame) const
{
    if (Frame < 0)
    {
        return 0;
    }
    const FInputEntry& Entry = RemoteInputs[Frame % HistoryCapacity];
    return Entry.Frame == Frame ? Entry.Mask : 0;
}

void FRollbackSession::PollPackets(int32& FirstMispredictedFrame)
{
    FRollbackInputPacket Packet;
    // Bound polling so the local tick remains responsive even if a transport queues a large burst.
    for (int32 PacketIndex = 0; PacketIndex < 512 && Transport.ReceivePacket(Packet); ++PacketIndex)
    {
        if (Packet.InputCount > FRollbackInputPacket::HistoryCapacity || Packet.LatestFrame < -1 ||
            int64{Packet.LatestFrame} >= int64{CurrentFrame} + HistoryCapacity / 2)
        {
            continue;
        }
        const int32 Ack = FMath::Min(Packet.AckFrame, LatestLocalFrame);
        if (Ack > PeerAckFrame)
        {
            const FInputEntry& Local = LocalInputs[Ack % HistoryCapacity];
            if (Local.Frame == Ack && Local.FirstSentAt >= 0)
            {
                const double Sample = (Transport.GetCurrentTimeSeconds() - Local.FirstSentAt) * 1000.0;
                Stats.SmoothedRttMs = Stats.SmoothedRttMs > 0 ? FMath::Lerp(Stats.SmoothedRttMs, Sample, .125) : Sample;
            }
            PeerAckFrame = Ack;
        }
        if (Packet.LatestFrame >= RemoteFrontier)
        {
            RemoteFrontier = Packet.LatestFrame;
            PeerFrameAdvantage = FMath::Clamp<int32>(Packet.LocalFrameAdvantage, -32, 32);
        }
        for (int32 Age = 0; Age < Packet.InputCount; ++Age)
        {
            const int32 Frame = Packet.LatestFrame - Age;
            if (Frame < 0 || Frame <= RemoteFrame || Frame < CurrentFrame - MaxRollbackFrames)
            {
                continue;
            }
            FInputEntry& Entry = RemoteInputs[Frame % HistoryCapacity];
            if (Entry.Frame == Frame && Entry.bConfirmed)
            {
                continue;
            }
            const uint16 Mask = Packet.RedundantInputs[Age] & 0x0FFFu;
            if (Frame < CurrentFrame && Entry.Frame == Frame && Entry.Mask != Mask)
            {
                FirstMispredictedFrame = FMath::Min(FirstMispredictedFrame, Frame);
            }
            Entry = {Frame, Mask, true};
        }
        const int32 ChecksumFrame = Packet.ChecksumFrame;
        if (ChecksumFrame >= 0 && ChecksumFrame > CurrentFrame - HistoryCapacity &&
            int64{ChecksumFrame} < int64{CurrentFrame} + HistoryCapacity / 2)
        {
            FChecksumEntry& Entry = PeerChecksums[ChecksumFrame % HistoryCapacity];
            if (Entry.Frame < ChecksumFrame)
            {
                Entry = {ChecksumFrame, Packet.ChecksumValue, false};
            }
        }
        while (RemoteFrame + 1 < MAX_int32)
        {
            const int32 NextFrame = RemoteFrame + 1;
            const FInputEntry& Next = RemoteInputs[NextFrame % HistoryCapacity];
            if (Next.Frame != NextFrame || !Next.bConfirmed)
            {
                break;
            }
            RemoteFrame = NextFrame;
        }
    }
}

void FRollbackSession::SendInputs()
{
    FRollbackInputPacket Packet;
    Packet.AckFrame = RemoteFrame;
    Packet.LatestFrame = LatestLocalFrame;
    bSendGapRecovery = !bSendGapRecovery;
    if (bSendGapRecovery && int64{LatestLocalFrame} - PeerAckFrame > FRollbackInputPacket::HistoryCapacity)
    {
        Packet.LatestFrame = PeerAckFrame + FRollbackInputPacket::HistoryCapacity;
    }
    Packet.LocalFrameAdvantage = static_cast<int8>(FMath::Clamp(LatestLocalFrame - RemoteFrontier, -32, 32));
    for (int32 Age = 0; Age < FRollbackInputPacket::HistoryCapacity && Age <= Packet.LatestFrame; ++Age)
    {
        const int32 Frame = Packet.LatestFrame - Age;
        FInputEntry& Entry = LocalInputs[Frame % HistoryCapacity];
        if (Entry.Frame != Frame)
        {
            break;
        }
        if (Entry.FirstSentAt < 0)
        {
            Entry.FirstSentAt = Transport.GetCurrentTimeSeconds();
        }
        Packet.RedundantInputs[Packet.InputCount++] = Entry.Mask;
    }
    if (ConfirmedFrame >= 0)
    {
        // Repeat each confirmed checkpoint until we reach the next one.
        const int32 HashFrame = ConfirmedFrame - ConfirmedFrame % 30;
        uint32 Hash = 0;
        if (GetConfirmedChecksum(HashFrame, Hash))
        {
            Packet.ChecksumFrame = HashFrame;
            Packet.ChecksumValue = Hash;
        }
    }
    Transport.SendPacket(Packet);
}

void FRollbackSession::StepFrame(int32 Frame, uint16 PriorRemoteInput, bool bReplay)
{
    Simulation.SaveState(StateHistory[Frame % StateCapacity]);
    FInputEntry& Remote = RemoteInputs[Frame % HistoryCapacity];
    if (Remote.Frame != Frame || !Remote.bConfirmed)
    {
        Remote = {Frame, PriorRemoteInput, false};
    }
    FFrameInputPair Pair{{}, true};
    Pair.PlayerInput[LocalSide] = LocalInputs[Frame % HistoryCapacity].Mask;
    Pair.PlayerInput[1 - LocalSide] = Remote.Mask;
    Simulation.StepSimulation(Pair, bReplay);
    FMatchStateSnapshot After;
    Simulation.SaveState(After);
    Checksums[Frame % HistoryCapacity] = {Frame, ComputeSnapshotChecksum(After), false};
    if (WitnessStates)
    {
        WitnessStates[Frame % HistoryCapacity] = After;
    }
}

void FRollbackSession::ReplayFrom(int32 Frame)
{
    const int32 Depth = CurrentFrame - Frame;
    check(Depth > 0 && Depth <= MaxRollbackFrames);
    Simulation.LoadState(StateHistory[Frame % StateCapacity]);
    for (int32 ReplayFrame = Frame; ReplayFrame < CurrentFrame; ++ReplayFrame)
    {
        StepFrame(ReplayFrame, RemoteInputAt(ReplayFrame - 1), true);
    }
    ++Stats.TotalRollbacks;
    Stats.LastRollbackDepth = Depth;
    Stats.MaxRollbackDepth = FMath::Max(Stats.MaxRollbackDepth, Depth);
}

void FRollbackSession::ConfirmFrames()
{
    ConfirmedFrame = FMath::Min3(CurrentFrame - 1, RemoteFrame, PeerAckFrame);
    for (FChecksumEntry& Peer : PeerChecksums)
    {
        uint32 Local = 0;
        if (Peer.Frame < 0 || Peer.bCompared || !GetConfirmedChecksum(Peer.Frame, Local))
        {
            continue;
        }
        Peer.bCompared = true;
        ++Stats.ChecksumsCompared;
        if (Local != Peer.Value)
        {
            ++Stats.DesyncCount;
            if (OnDesyncDetected)
            {
                OnDesyncDetected(Peer.Frame, Local, Peer.Value);
            }
        }
    }
}

bool FRollbackSession::ShouldTimeSyncStall()
{
    if (RemoteFrontier < 0)
    {
        return false;
    }
    FrameAdvantage[AdvantageIndex] = FMath::Clamp(LatestLocalFrame - RemoteFrontier - PeerFrameAdvantage, -32, 32);
    AdvantageIndex = (AdvantageIndex + 1) % UE_ARRAY_COUNT(FrameAdvantage);
    AdvantageCount = FMath::Min(AdvantageCount + 1, static_cast<int32>(UE_ARRAY_COUNT(FrameAdvantage)));
    if (TimeSyncCooldown > 0)
    {
        --TimeSyncCooldown;
        return false;
    }
    int32 Sum = 0;
    for (const int32 Sample : FrameAdvantage)
    {
        Sum += Sample;
    }
    if (AdvantageCount == UE_ARRAY_COUNT(FrameAdvantage) && Sum > 4 * AdvantageCount)
    {
        TimeSyncCooldown = UE_ARRAY_COUNT(FrameAdvantage);
        ++Stats.TimeSyncStalls;
        return true;
    }
    return false;
}

bool FRollbackSession::TickRollbackFrame(uint16 RawLocalInput, bool bAdvance)
{
    Stats.LastRollbackDepth = 0;
    int32 FirstMispredictedFrame = MAX_int32;
    PollPackets(FirstMispredictedFrame);
    if (FirstMispredictedFrame < CurrentFrame)
    {
        ReplayFrom(FirstMispredictedFrame);
    }
    ConfirmFrames();
    if (!bAdvance || CurrentFrame >= MAX_int32 - HistoryCapacity)
    {
        SendInputs();
        return false;
    }
    const int32 Scheduled = CurrentFrame + InputDelay;
    if (Scheduled > LatestLocalFrame)
    {
        LocalInputs[Scheduled % HistoryCapacity] = {Scheduled, static_cast<uint16>(RawLocalInput & 0x0FFFu), true};
        LatestLocalFrame = Scheduled;
    }
    SendInputs();
    if (CurrentFrame - ConfirmedFrame - 1 >= MaxRollbackFrames)
    {
        ++Stats.PredictionStalls;
        return false;
    }
    if (ShouldTimeSyncStall())
    {
        return false;
    }
    StepFrame(CurrentFrame, RemoteInputAt(CurrentFrame - 1), false);
    ++CurrentFrame;
    return true;
}

bool FRollbackSession::GetConfirmedChecksum(int32 Frame, uint32& OutChecksum) const
{
    if (Frame < 0 || Frame > ConfirmedFrame)
    {
        return false;
    }
    const FChecksumEntry& Checksum = Checksums[Frame % HistoryCapacity];
    if (Checksum.Frame != Frame)
    {
        return false;
    }
    OutChecksum = Checksum.Value;
    return true;
}

const FMatchStateSnapshot* FRollbackSession::GetWitnessState(int32 Frame) const
{
    uint32 Hash = 0;
    return WitnessStates && GetConfirmedChecksum(Frame, Hash) ? &WitnessStates[Frame % HistoryCapacity] : nullptr;
}
