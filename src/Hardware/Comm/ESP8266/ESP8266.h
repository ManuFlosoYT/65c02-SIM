#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include "Hardware/Core/IBusDevice.h"
#include "Hardware/Comm/ESP8266/ATHandler.h"
#include "Hardware/Comm/ESP8266/NetworkLoop.h"
#include "Hardware/Comm/ESP8266/NetworkTrafficLogger.h"

namespace Hardware {

class ESP8266 final : public IBusDevice {
public:
    ESP8266();
    ~ESP8266() override;

    ESP8266(const ESP8266&) = delete;
    ESP8266& operator=(const ESP8266&) = delete;
    ESP8266(ESP8266&&) = delete;
    ESP8266& operator=(ESP8266&&) = delete;

    void Reset() override;

    Byte Read(Word address) override;
    Byte ReadDirect(Word address) override;
    void Write(Word address, Byte data) override;
    [[nodiscard]] std::string GetName() const override;

    bool SaveState(std::ostream& out) const override;
    bool LoadState(std::istream& inStream) override;

    inline void RecordTraffic(TrafficDirection dir, TrafficChannel ch, int linkId, std::string_view tag,
                              std::string_view payload) {
        trafficLogger.Record(dir, ch, linkId, tag, payload);
    }
    [[nodiscard]] inline std::vector<TrafficPacket> GetTrafficLog() const { return trafficLogger.GetTrafficLog(); }
    inline void ClearTrafficLog() { trafficLogger.ClearTrafficLog(); }
    inline void SetSnifferPaused(bool paused) { trafficLogger.SetSnifferPaused(paused); }
    [[nodiscard]] inline bool IsSnifferPaused() const { return trafficLogger.IsSnifferPaused(); }
    [[nodiscard]] NetworkTrafficLogger& GetTrafficLogger() { return trafficLogger; }
    [[nodiscard]] const NetworkTrafficLogger& GetTrafficLogger() const { return trafficLogger; }
    void SetRxByteCallback(std::function<void(Byte)> callback);

    void EnqueueResponse(std::string_view response);
    void EnqueueIPD(int linkId, const char* data, size_t bytesRead);
    void EnqueueLinkClosedResponse(int linkId);
    [[nodiscard]] inline bool IsRxBufferFull() const noexcept {
        const uint32_t head = rxHead.load(std::memory_order_acquire);
        const uint32_t tail = rxTail.load(std::memory_order_acquire);
        return (head - tail) >= 2048;
    }
    [[nodiscard]] inline bool IsMuxEnabled() const noexcept { return atHandler.IsMuxEnabled(); }
    [[nodiscard]] inline bool HasRxData() const noexcept {
        return (statusReg.load(std::memory_order_relaxed) & 0x80) != 0;
    }
    bool TryPopRxByte(Byte& outByte);

    [[nodiscard]] ATHandler& GetATHandler() { return atHandler; }
    [[nodiscard]] const ATHandler& GetATHandler() const { return atHandler; }
    [[nodiscard]] NetworkLoop& GetNetworkLoop() { return networkLoop; }
    [[nodiscard]] const NetworkLoop& GetNetworkLoop() const { return networkLoop; }

private:
    static constexpr size_t kRxBufferSize = 65536;
    static constexpr uint32_t kRxBufferMask = 0xFFFFU;

    // Separate statusReg onto its own cache line to eliminate CL0 false sharing with HasPendingInput().
    alignas(64) std::atomic<Byte> statusReg{0};
    Byte ctrlReg{0};

    alignas(64) std::atomic<uint32_t> rxHead{0};
    alignas(64) std::atomic<uint32_t> rxTail{0};
    std::unique_ptr<Byte[]> rxBuffer;
    mutable std::mutex rxProducerMutex;
    mutable std::mutex rxCallbackMutex;

    NetworkTrafficLogger trafficLogger;
    std::function<void(Byte)> rxByteCallback;

    NetworkLoop networkLoop;
    ATHandler atHandler;
};

}  // namespace Hardware
