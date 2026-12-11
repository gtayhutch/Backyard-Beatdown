#include "LoopbackRollbackTransport.h"
#include "Math/UnrealMathUtility.h"

FLoopbackRollbackTransport::FLoopbackRollbackTransport(const FLoopbackNetworkConfig& InConfig)
    : Config(InConfig), NetworkRng(InConfig.NetworkSeed)
{
    Config.OneWayLatencyMs = FMath::Clamp(Config.OneWayLatencyMs, 0.0f, 200.0f);
    Config.JitterMs = FMath::Clamp(Config.JitterMs, 0.0f, 200.0f);
    Config.PacketLossPercent = FMath::Clamp(Config.PacketLossPercent, 0.0f, 100.0f);
    Inbox.Reserve(QueueCapacity);
}

FLoopbackRollbackTransport::~FLoopbackRollbackTransport()
{
    if (Peer)
    {
        Peer->Peer = nullptr;
        Peer = nullptr;
    }
}

void FLoopbackRollbackTransport::Connect(FLoopbackRollbackTransport& First, FLoopbackRollbackTransport& Second)
{
    check(&First != &Second && !First.Peer && !Second.Peer);
    First.Peer = &Second;
    Second.Peer = &First;
    Second.NetworkRng.Next();
}

void FLoopbackRollbackTransport::AdvanceClock(double DeltaSeconds)
{
    CurrentTime += FMath::Max(0.0, DeltaSeconds);
}

void FLoopbackRollbackTransport::SendPacket(const FRollbackInputPacket& Packet)
{
    ++Sent;
    const double LossRoll = (NetworkRng.Next() % 10000) * 0.01;
    if (!Peer || LossRoll < Config.PacketLossPercent || Peer->Inbox.Num() == QueueCapacity)
    {
        ++Dropped;
        return;
    }
    const double Jitter = (static_cast<int32>(NetworkRng.Next() % 20001) - 10000) * .0001 * Config.JitterMs;
    const double WaitMs = FMath::Max(0.0, Config.OneWayLatencyMs + Jitter);
    Peer->Inbox.Add({Packet, CurrentTime + WaitMs * .001});
}

bool FLoopbackRollbackTransport::ReceivePacket(FRollbackInputPacket& OutPacket)
{
    int32 Earliest = INDEX_NONE;
    double Arrival = CurrentTime;
    for (int32 Index = 0; Index < Inbox.Num(); ++Index)
    {
        if (Inbox[Index].ArrivalTime <= Arrival)
        {
            Earliest = Index;
            Arrival = Inbox[Index].ArrivalTime;
        }
    }
    if (Earliest == INDEX_NONE)
    {
        return false;
    }
    OutPacket = Inbox[Earliest].Packet;
    Inbox.RemoveAtSwap(Earliest, EAllowShrinking::No);
    return true;
}

double FLoopbackRollbackTransport::GetLossPercent() const
{
    return Sent ? static_cast<double>(Dropped) * 100.0 / static_cast<double>(Sent) : 0.0;
}
