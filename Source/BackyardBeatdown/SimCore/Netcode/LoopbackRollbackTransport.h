#pragma once

#include "IRollbackTransport.h"
#include "Containers/Array.h"
#include "../Math/FixedMath.h"

struct FLoopbackNetworkConfig
{
    float OneWayLatencyMs = 60.0f;
    float JitterMs = 15.0f;
    float PacketLossPercent = 5.0f;
    uint32 NetworkSeed = 0xC1870395u;
};

class BACKYARDBEATDOWN_API FLoopbackRollbackTransport final : public IRollbackTransport
{
public:
    explicit FLoopbackRollbackTransport(const FLoopbackNetworkConfig& InConfig = {});
    ~FLoopbackRollbackTransport() override;
    FLoopbackRollbackTransport(const FLoopbackRollbackTransport&) = delete;
    FLoopbackRollbackTransport& operator=(const FLoopbackRollbackTransport&) = delete;

    static void Connect(FLoopbackRollbackTransport& First, FLoopbackRollbackTransport& Second);
    void AdvanceClock(double DeltaSeconds);
    void SendPacket(const FRollbackInputPacket& Packet) override;
    bool ReceivePacket(FRollbackInputPacket& OutPacket) override;
    double GetCurrentTimeSeconds() const override { return CurrentTime; }
    double GetLossPercent() const;
    double GetConfiguredRttMs() const { return Config.OneWayLatencyMs * 2.0; }

private:
    struct FQueuedPacket
    {
        FRollbackInputPacket Packet;
        double ArrivalTime = 0;
    };
    static constexpr int32 QueueCapacity = 512;
    FLoopbackRollbackTransport* Peer = nullptr;
    FLoopbackNetworkConfig Config;
    TArray<FQueuedPacket> Inbox;
    FSimRng NetworkRng;
    double CurrentTime = 0;
    uint64 Sent = 0;
    uint64 Dropped = 0;
};
