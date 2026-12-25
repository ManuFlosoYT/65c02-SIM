#include "Hardware/Core/BusTelemetry.h"

#include <bit>

namespace Hardware {

BusTelemetry::ProfilerData* BusTelemetry::EnsureProfilerData() {
    const std::scoped_lock lock(allocMutex);
    if (profilerData == nullptr) {
        profilerData = std::make_unique<ProfilerData>();
    }
    return profilerData.get();
}

BusTelemetry::HeatmapData* BusTelemetry::EnsureHeatmapData() {
    const std::scoped_lock lock(allocMutex);
    if (heatmapData == nullptr) {
        heatmapData = std::make_unique<HeatmapData>();
    }
    return heatmapData.get();
}

std::array<uint8_t, BUS_SIZE>* BusTelemetry::EnsureCDLMap() {
    const std::scoped_lock lock(allocMutex);
    if (cdlMap == nullptr) {
        cdlMap = std::make_unique<std::array<uint8_t, BUS_SIZE>>();
    }
    return cdlMap.get();
}

void BusTelemetry::SetProfilingEnabled(bool enabled) {
    if (enabled) {
        EnsureProfilerData();
    }
    profilingEnabled.store(enabled, std::memory_order_release);
}

void BusTelemetry::SetHeatmapEnabled(bool enabled) {
    if (enabled) {
        EnsureHeatmapData();
    }
    heatmapEnabled.store(enabled, std::memory_order_release);
    if (!enabled) {
        ClearHeatmap();
    }
}

void BusTelemetry::DecayHeatmap(uint8_t amount) noexcept {
    if (!heatmapEnabled.load(std::memory_order_acquire) ||
        !heatmapDirty.load(std::memory_order_acquire) || heatmapData == nullptr) {
        return;
    }
    bool anyRemaining = false;
    for (size_t wordIdx = 0; wordIdx < dirtyHeatPages.size(); ++wordIdx) {
        uint64_t mask = dirtyHeatPages[wordIdx].exchange(0, std::memory_order_acq_rel);
        uint64_t remainingMask = 0;
        while (mask != 0U) {
            const auto bitIdx = static_cast<size_t>(std::countr_zero(mask));
            mask &= mask - 1U;
            const size_t page = (wordIdx << 6U) + bitIdx;
            const size_t base = page << 8U;
            bool pageHasHeat = false;
            for (size_t offset = 0; offset < 256; ++offset) {
                const size_t idx = base + offset;
                uint8_t r = heatmapData->readHeat[idx].load(std::memory_order_relaxed);
                if (r > 0) {
                    const uint8_t nextR = (r > amount) ? static_cast<uint8_t>(r - amount) : 0;
                    heatmapData->readHeat[idx].store(nextR, std::memory_order_relaxed);
                    if (nextR > 0) {
                        pageHasHeat = true;
                    }
                }
                uint8_t w = heatmapData->writeHeat[idx].load(std::memory_order_relaxed);
                if (w > 0) {
                    const uint8_t nextW = (w > amount) ? static_cast<uint8_t>(w - amount) : 0;
                    heatmapData->writeHeat[idx].store(nextW, std::memory_order_relaxed);
                    if (nextW > 0) {
                        pageHasHeat = true;
                    }
                }
            }
            if (pageHasHeat) {
                remainingMask |= (uint64_t{1} << bitIdx);
            }
        }
        if (remainingMask != 0U) {
            dirtyHeatPages[wordIdx].fetch_or(remainingMask, std::memory_order_release);
            anyRemaining = true;
        }
    }
    if (!anyRemaining) {
        bool stillEmpty = true;
        for (const auto& dirtyWord : dirtyHeatPages) {
            if (dirtyWord.load(std::memory_order_acquire) != 0U) {
                stillEmpty = false;
                break;
            }
        }
        if (stillEmpty) {
            heatmapDirty.store(false, std::memory_order_release);
        }
    }
}

}  // namespace Hardware
