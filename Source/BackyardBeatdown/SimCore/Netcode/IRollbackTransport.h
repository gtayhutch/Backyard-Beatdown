#pragma once

#include "CoreTypes.h"
#include <type_traits>

#pragma pack(push, 1)
struct FRollbackInputPacket
{
    static constexpr uint8 HistoryCapacity = 8;

    int32 LatestFrame = -1;
    int32 AckFrame = -1;
    int8 LocalFrameAdvantage = 0;
    uint8 InputCount = 0;
    uint16 RedundantInputs[HistoryCapacity]{};
    int32 ChecksumFrame = -1;
    uint32 ChecksumValue = 0;
};
#pragma pack(pop)

static_assert(sizeof(FRollbackInputPacket) == 34);
static_assert(std::is_trivially_copyable_v<FRollbackInputPacket>);

class IRollbackTransport
{
public:
    virtual ~IRollbackTransport() = default;
    virtual void SendPacket(const FRollbackInputPacket& Packet) = 0;
    virtual bool ReceivePacket(FRollbackInputPacket& OutPacket) = 0;
    virtual double GetCurrentTimeSeconds() const = 0;
};
