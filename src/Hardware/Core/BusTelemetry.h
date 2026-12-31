#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>

#include "Hardware/Core/HardwareConstants.h"
#include "Hardware/Core/IBusDevice.h"

namespace Hardware {

constexpr Word MAX_ADDR = 0xFFFF;
constexpr uint32_t BUS_SIZE = static_cast<uint32_t>(kBusSize);

enum CDLFlags : uint8_t {
    CDL_NONE = 0,
    CDL_OPCODE = 1 << 0,
    CDL_DATA = 1 << 1,
    CDL_ZP_POINTER = 1 << 2,
    CDL_OPERAND = 1 << 3,
};

struct BusTelemetry {
    struct ProfilerData {
        alignas(kCacheLineSize) std::array<uint32_t, BUS_SIZE> counts{};
        alignas(kCacheLineSize) std::array<uint8_t, kCacheLineSize> pad1{};
        std::array<uint32_t, BUS_SIZE> readCounts{};
        alignas(kCacheLineSize) std::array<uint8_t, kCacheLineSize> pad2{};
        std::array<uint32_t, BUS_SIZE> writeCounts{};
    };

    struct HeatmapData {
        std::array<std::atomic<uint8_t>, BUS_SIZE> readHeat{};
        std::array<std::atomic<uint8_t>, BUS_SIZE> writeHeat{};
    };

    inline void LogRead(Word address) noexcept {
        if (profilingEnabled.load(std::memory_order_acquire)) [[unlikely]] {
            profilerData->counts[address]++;
            profilerData->readCounts[address]++;
        }
        if (heatmapEnabled.load(std::memory_order_acquire)) [[unlikely]] {
            heatmapData->readHeat[address].store(255, std::memory_order_relaxed);
            MarkHeatPageDirty(address);
        }
    }

    inline void LogWrite(Word address) noexcept {
        if (profilingEnabled.load(std::memory_order_acquire)) [[unlikely]] {
            profilerData->counts[address]++;
            profilerData->writeCounts[address]++;
        }
        if (heatmapEnabled.load(std::memory_order_acquire)) [[unlikely]] {
            heatmapData->writeHeat[address].store(255, std::memory_order_relaxed);
            MarkHeatPageDirty(address);
        }
    }

    inline void LogCDL(Word address, uint8_t flags) {
        if (cdlMap == nullptr) [[unlikely]] {
            EnsureCDLMap();
        }
        auto& map = *cdlMap;
        if ((map[address] & flags) != flags) [[unlikely]] {
            map[address] |= flags;
        }
    }

    [[nodiscard]] inline uint8_t GetCDL(Word address) const noexcept {
        if (cdlMap == nullptr) {
            return CDL_NONE;
        }
        return (*cdlMap)[address];
    }

    inline void ClearCDL() noexcept {
        if (cdlMap == nullptr) {
            return;
        }
        cdlMap->fill(CDL_NONE);
    }

    [[nodiscard]] inline const std::array<uint8_t, BUS_SIZE>& GetCDLMap() const {
        if (cdlMap == nullptr) {
            static const std::array<uint8_t, BUS_SIZE> kEmptyCdl{};
            return kEmptyCdl;
        }
        return *cdlMap;
    }

    [[nodiscard]] inline std::array<uint8_t, BUS_SIZE>& GetCDLMap() {
        return *EnsureCDLMap();
    }

    void SetProfilingEnabled(bool enabled);

    [[nodiscard]] inline bool IsProfilingEnabled() const noexcept {
        return profilingEnabled.load(std::memory_order_acquire);
    }

    inline void ClearProfiler() noexcept {
        if (profilerData == nullptr) {
            return;
        }
        profilerData->counts.fill(0);
        profilerData->readCounts.fill(0);
        profilerData->writeCounts.fill(0);
    }

    inline uint32_t* GetProfilerCounts() {
        return EnsureProfilerData()->counts.data();
    }

    inline uint32_t* GetProfilerReadCounts() {
        return EnsureProfilerData()->readCounts.data();
    }

    inline uint32_t* GetProfilerWriteCounts() {
        return EnsureProfilerData()->writeCounts.data();
    }

    void SetHeatmapEnabled(bool enabled);

    [[nodiscard]] inline bool IsHeatmapEnabled() const noexcept {
        return heatmapEnabled.load(std::memory_order_acquire);
    }

    inline void ClearHeatmap() noexcept {
        if (heatmapData == nullptr) {
            return;
        }
        for (auto& dirtyWord : dirtyHeatPages) {
            dirtyWord.store(0, std::memory_order_relaxed);
        }
        for (auto& r : heatmapData->readHeat) {
            r.store(0, std::memory_order_relaxed);
        }
        for (auto& w : heatmapData->writeHeat) {
            w.store(0, std::memory_order_relaxed);
        }
        heatmapDirty.store(false, std::memory_order_release);
    }

    void DecayHeatmap(uint8_t amount) noexcept;

    [[nodiscard]] inline uint8_t GetReadHeat(Word address) const noexcept {
        if (!heatmapEnabled.load(std::memory_order_acquire) || heatmapData == nullptr) {
            return 0;
        }
        return heatmapData->readHeat[address].load(std::memory_order_relaxed);
    }

    [[nodiscard]] inline uint8_t GetWriteHeat(Word address) const noexcept {
        if (!heatmapEnabled.load(std::memory_order_acquire) || heatmapData == nullptr) {
            return 0;
        }
        return heatmapData->writeHeat[address].load(std::memory_order_relaxed);
    }

    [[nodiscard]] inline bool HasActiveHooks() const noexcept {
        return profilingEnabled.load(std::memory_order_acquire) ||
               heatmapEnabled.load(std::memory_order_acquire);
    }

   private:
    inline void MarkHeatPageDirty(Word address) noexcept {
        const size_t page = static_cast<size_t>(address) >> 8U;
        const size_t wordIdx = page >> 6U;
        const uint64_t bit = uint64_t{1} << (page & 63U);
        auto& dirtyWord = dirtyHeatPages[wordIdx];
        if ((dirtyWord.load(std::memory_order_relaxed) & bit) == 0U) [[unlikely]] {
            dirtyWord.fetch_or(bit, std::memory_order_release);
        }
        if (!heatmapDirty.load(std::memory_order_relaxed)) [[unlikely]] {
            heatmapDirty.store(true, std::memory_order_release);
        }
    }

    ProfilerData* EnsureProfilerData();
    HeatmapData* EnsureHeatmapData();
    std::array<uint8_t, BUS_SIZE>* EnsureCDLMap();

    alignas(kCacheLineSize) std::atomic<bool> profilingEnabled{false};
    std::atomic<bool> heatmapEnabled{false};
    std::atomic<bool> heatmapDirty{false};
    alignas(kCacheLineSize) std::array<std::atomic<uint64_t>, 4> dirtyHeatPages{};

    std::unique_ptr<ProfilerData> profilerData;
    std::unique_ptr<HeatmapData> heatmapData;
    std::unique_ptr<std::array<uint8_t, BUS_SIZE>> cdlMap;
    std::mutex allocMutex;
};

}  // namespace Hardware
