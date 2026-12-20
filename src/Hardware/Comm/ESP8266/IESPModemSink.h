#pragma once

#include <cstddef>
#include <string_view>

#include "Hardware/Comm/ESP8266/NetworkTrafficLogger.h"

namespace Hardware {

class IESPModemSink {
public:
    IESPModemSink() = default;
    virtual ~IESPModemSink() = default;

    IESPModemSink(const IESPModemSink&) = delete;
    IESPModemSink& operator=(const IESPModemSink&) = delete;
    IESPModemSink(IESPModemSink&&) = delete;
    IESPModemSink& operator=(IESPModemSink&&) = delete;

    virtual void EnqueueResponse(std::string_view response) = 0;
    virtual void EnqueueIPD(int linkId, const char* data, size_t bytesRead) = 0;
    virtual void EnqueueLinkClosedResponse(int linkId) = 0;
    virtual void RecordTraffic(TrafficDirection dir, TrafficChannel ch, int linkId, std::string_view tag,
                               std::string_view payload) = 0;
    [[nodiscard]] virtual bool IsMuxEnabled() const noexcept = 0;
    [[nodiscard]] virtual bool IsRxBufferFull() const noexcept = 0;
    [[nodiscard]] virtual bool IsSnifferPaused() const noexcept = 0;
};

}  // namespace Hardware
