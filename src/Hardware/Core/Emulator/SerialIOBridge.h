#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <mutex>
#include <string_view>

#include "Hardware/Comm/ESP8266/ESP8266.h"

namespace Hardware {
class ACIA;
}

namespace Core {

class SerialIOBridge {
public:
    SerialIOBridge() = default;
    ~SerialIOBridge() = default;

    SerialIOBridge(const SerialIOBridge&) = delete;
    SerialIOBridge& operator=(const SerialIOBridge&) = delete;
    SerialIOBridge(SerialIOBridge&&) = delete;
    SerialIOBridge& operator=(SerialIOBridge&&) = delete;

    void Clear();
    void InjectKey(char key);
    void InjectText(std::string_view text);

    [[nodiscard]] inline bool HasInput() const noexcept {
        return (pendingFlags.load(std::memory_order_relaxed) & kFlagHasInput) != 0U;
    }
    [[nodiscard]] inline bool HasPendingInput(const Hardware::ESP8266& esp8266) const noexcept {
        const uint8_t flags = pendingFlags.load(std::memory_order_relaxed);
        if (flags == 0U) [[likely]] {
            return false;
        }
        return ((flags & kFlagHasInput) != 0U) || esp8266.HasRxData();
    }

    [[nodiscard]] inline int GetBaudDelay() const noexcept { return baudDelay; }
    inline void SetBaudDelay(int delay) noexcept { baudDelay = delay; }

    inline void DecrementBaudDelay(int count = 1) noexcept {
        if (baudDelay > 0) [[unlikely]] {
            baudDelay = (baudDelay > count) ? (baudDelay - count) : 0;
        }
    }

    void ProcessSerialInput(Hardware::ACIA& acia, int targetIps, std::atomic<bool>& pendingInterruptAny, Hardware::ESP8266* esp8266 = nullptr);
    void ForwardOutputIfBridged(char c, Hardware::ESP8266& esp8266);

    void SerializeBuffer(std::ostream& out) const;
    bool DeserializeBuffer(std::istream& inStream);

    void SetACIAESPBridge(bool enabled) noexcept {
        if (enabled) {
            pendingFlags.fetch_or(kFlagEspBridge, std::memory_order_relaxed);
        } else {
            pendingFlags.fetch_and(static_cast<uint8_t>(~static_cast<unsigned>(kFlagEspBridge)),
                                   std::memory_order_relaxed);
        }
    }
    [[nodiscard]] bool IsACIAESPBridge() const noexcept {
        return (pendingFlags.load(std::memory_order_relaxed) & kFlagEspBridge) != 0U;
    }

private:
    static constexpr size_t BUFFER_SIZE = 4096;
    static constexpr uint8_t kFlagHasInput = 0x01U;
    static constexpr uint8_t kFlagEspBridge = 0x02U;

    // Isolate hot flag byte from bufferMutex so HasPendingInput stays contention-free
    alignas(64) std::atomic<uint8_t> pendingFlags{0};

    // Isolate emu-private baud timing on its own cache line away from bufferMutex
    alignas(64) int baudDelay = 0;
    int cachedBaudRate = 0;
    int cachedTargetIps = 0;
    int cachedFrameBits = 0;
    int cachedBaudDelay = 0;

    alignas(64) mutable std::mutex bufferMutex;
    size_t head = 0;
    size_t tail = 0;
    size_t count = 0;
    std::array<char, BUFFER_SIZE> inputBuffer{};
};

} // namespace Core

