#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "Hardware/Core/IBusDevice.h"
#include "Hardware/Comm/ESP8266/ATHandler.h"
#include "Hardware/Comm/ESP8266/ESPRxRingBuffer.h"
#include "Hardware/Comm/ESP8266/IESPModemSink.h"
#include "Hardware/Comm/ESP8266/NetworkLoop.h"
#include "Hardware/Comm/ESP8266/NetworkTrafficLogger.h"

namespace Hardware {

class ESP8266 final : public IBusDevice, public IESPModemSink {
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
                              std::string_view payload) override {
        trafficLogger.Record(dir, ch, linkId, tag, payload);
    }
    [[nodiscard]] inline std::vector<TrafficPacket> GetTrafficLog() const { return trafficLogger.GetTrafficLog(); }
    inline void ClearTrafficLog() { trafficLogger.ClearTrafficLog(); }
    inline void SetSnifferPaused(bool paused) { trafficLogger.SetSnifferPaused(paused); }
    [[nodiscard]] inline bool IsSnifferPaused() const noexcept override { return trafficLogger.IsSnifferPaused(); }
    [[nodiscard]] NetworkTrafficLogger& GetTrafficLogger() { return trafficLogger; }
    [[nodiscard]] const NetworkTrafficLogger& GetTrafficLogger() const { return trafficLogger; }
    void SetRxByteCallback(std::function<void(Byte)> callback);

    void EnqueueResponse(std::string_view response) override;
    void EnqueueIPD(int linkId, const char* data, size_t bytesRead) override;
    void EnqueueLinkClosedResponse(int linkId) override;
    [[nodiscard]] inline bool IsRxBufferFull() const noexcept override { return rxRing.IsFull(); }
    [[nodiscard]] inline bool IsMuxEnabled() const noexcept override { return atHandler.IsMuxEnabled(); }
    [[nodiscard]] inline bool HasRxData() const noexcept { return rxRing.HasData(); }
    bool TryPopRxByte(Byte& outByte);

    [[nodiscard]] ATHandler& GetATHandler() { return atHandler; }
    [[nodiscard]] const ATHandler& GetATHandler() const { return atHandler; }
    [[nodiscard]] NetworkLoop& GetNetworkLoop() { return networkLoop; }
    [[nodiscard]] const NetworkLoop& GetNetworkLoop() const { return networkLoop; }

private:
    ESPRxRingBuffer rxRing;
    Byte ctrlReg{0};

    NetworkTrafficLogger trafficLogger;

    NetworkLoop networkLoop;
    ATHandler atHandler;
};

}  // namespace Hardware
