#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace Hardware {

enum class TrafficDirection : uint8_t {
    TX,
    RX,
    NetTX,
    NetRX
};

enum class TrafficChannel : uint8_t {
    ATCommand,
    ATResponse,
    DataPayload,
    TLS_HTTP,
    System
};

struct TrafficPacket {
    uint64_t timestampMs{0};
    TrafficDirection direction{TrafficDirection::TX};
    TrafficChannel channel{TrafficChannel::ATCommand};
    int linkId{-1};
    std::string tag;
    std::string payload;
};

class NetworkTrafficLogger {
public:
    NetworkTrafficLogger() = default;
    ~NetworkTrafficLogger() = default;

    NetworkTrafficLogger(const NetworkTrafficLogger&) = delete;
    NetworkTrafficLogger& operator=(const NetworkTrafficLogger&) = delete;
    NetworkTrafficLogger(NetworkTrafficLogger&&) = delete;
    NetworkTrafficLogger& operator=(NetworkTrafficLogger&&) = delete;

    inline void Record(TrafficDirection dir, TrafficChannel ch, int linkId, std::string_view tag,
                       std::string_view payload) {
        if (snifferPaused.load(std::memory_order_relaxed)) {
            return;
        }
        uint64_t nowMs = static_cast<uint64_t>(
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
                .count());
        std::lock_guard<std::mutex> lock(trafficMutex);
        if (count > 0U && payload.size() == 1U) {
            const size_t lastIdx = (head + kMaxTrafficPackets - 1U) & (kMaxTrafficPackets - 1U);
            auto& last = trafficLog[lastIdx];
            if (last.direction == dir && last.channel == ch && last.linkId == linkId &&
                last.tag == tag && last.payload.size() < 256U && nowMs >= last.timestampMs &&
                (nowMs - last.timestampMs) <= 5U) {
                last.payload.push_back(payload[0]);
                last.timestampMs = nowMs;
                version.fetch_add(1, std::memory_order_release);
                return;
            }
        }
        if (trafficLog.size() < kMaxTrafficPackets) {
            trafficLog.push_back(TrafficPacket{
                nowMs, dir, ch, linkId, std::string(tag), std::string(payload)
            });
            count = trafficLog.size();
            head = count & (kMaxTrafficPackets - 1U);
        } else {
            auto& slot = trafficLog[head];
            slot.timestampMs = nowMs;
            slot.direction = dir;
            slot.channel = ch;
            slot.linkId = linkId;
            slot.tag.assign(tag);
            if (slot.payload.capacity() > 4096U && payload.size() < slot.payload.capacity() / 4U) {
                std::string(payload).swap(slot.payload);
            } else {
                slot.payload.assign(payload);
            }
            head = (head + 1U) & (kMaxTrafficPackets - 1U);
        }
        version.fetch_add(1, std::memory_order_release);
    }

    [[nodiscard]] inline uint64_t GetVersion() const noexcept {
        return version.load(std::memory_order_acquire);
    }

    inline bool GetTrafficLogIfChanged(uint64_t& lastVersion, std::vector<TrafficPacket>& out) const {
        const uint64_t current = version.load(std::memory_order_acquire);
        if (current == lastVersion) {
            return false;
        }
        std::lock_guard<std::mutex> lock(trafficMutex);
        const uint64_t lockedVersion = version.load(std::memory_order_relaxed);
        if (lockedVersion == lastVersion) {
            return false;
        }
        CopyLogLocked(out);
        lastVersion = lockedVersion;
        return true;
    }

    [[nodiscard]] inline std::vector<TrafficPacket> GetTrafficLog() const {
        std::vector<TrafficPacket> out;
        std::lock_guard<std::mutex> lock(trafficMutex);
        CopyLogLocked(out);
        return out;
    }

    [[nodiscard]] inline std::vector<TrafficPacket> GetLog() const {
        return GetTrafficLog();
    }

    inline void ClearTrafficLog() {
        std::lock_guard<std::mutex> lock(trafficMutex);
        trafficLog.clear();
        trafficLog.shrink_to_fit();
        head = 0;
        count = 0;
        version.fetch_add(1, std::memory_order_release);
    }

    inline void Clear() {
        ClearTrafficLog();
    }

    inline void SetSnifferPaused(bool paused) {
        snifferPaused.store(paused, std::memory_order_relaxed);
    }

    inline void SetPaused(bool paused) {
        SetSnifferPaused(paused);
    }

    [[nodiscard]] inline bool IsSnifferPaused() const noexcept {
        return snifferPaused.load(std::memory_order_relaxed);
    }

    [[nodiscard]] inline bool IsPaused() const {
        return IsSnifferPaused();
    }

private:
    inline void CopyLogLocked(std::vector<TrafficPacket>& out) const {
        out.clear();
        out.reserve(count);
        if (count == 0) {
            return;
        }
        const size_t start = (count == kMaxTrafficPackets) ? head : 0;
        for (size_t i = 0; i < count; ++i) {
            out.push_back(trafficLog[(start + i) & (kMaxTrafficPackets - 1)]);
        }
    }

    static constexpr size_t kMaxTrafficPackets = 512;
    alignas(64) std::atomic<bool> snifferPaused{false};
    alignas(64) std::atomic<uint64_t> version{0};
    mutable std::mutex trafficMutex;
    size_t head{0};
    size_t count{0};
    std::vector<TrafficPacket> trafficLog;
};

}  // namespace Hardware
