#pragma once
#include <array>
#include <atomic>
#include <span>
#include <vector>

#include "Hardware/Core/BreakpointManager.h"
#include "Hardware/Core/BusAddressMapper.h"
#include "Hardware/Core/BusTelemetry.h"
#include "Hardware/Core/HardwareConstants.h"
#include "Hardware/Core/IBusDevice.h"
#include "Hardware/Core/ISerializable.h"
#include "Hardware/Core/MemoryMap.h"

namespace Hardware {

class Bus final : public ISerializable {
   public:
    Bus();
    void Init();
    void ClearDevices();

    bool SaveState(std::ostream& out) const override;
    bool LoadState(std::istream& inStream) override;

    [[nodiscard]] inline bool HasActiveHooks() const noexcept;

    void RegisterDevice(Word startAddress, Word endAddress, IBusDevice* device, bool enabled = true,
                        bool ignoreCollision = false, bool rebuild = true);

    // UI-only device (LCD, SDCard) registered for debugger inspection without bus mapping
    void RegisterVirtualDevice(IBusDevice* device, bool enabled = true);

    template <bool Debug>
    inline Byte Read(Word address);
    inline Byte Read(Word address);

    template <bool Debug>
    inline void Write(Word address, Byte data);
    inline void Write(Word address, Byte data);

    inline void WriteDirect(Word address, Byte data);
    [[nodiscard]] inline Byte ReadDirect(Word address) const;

    void SetWatchpointTarget(Hardware::BreakpointManager* target) noexcept {
        watchpointTarget = target;
        if (target != nullptr) {
            activeHooksMask.fetch_or(kHookWatchpoint, std::memory_order_release);
        } else {
            activeHooksMask.fetch_and(static_cast<uint8_t>(~static_cast<unsigned>(kHookWatchpoint)),
                                      std::memory_order_release);
        }
    }

    inline void SetProfilingEnabled(bool enabled);
    void ClearProfiler();
    inline uint32_t* GetProfilerCounts();
    inline uint32_t* GetProfilerReadCounts();
    inline uint32_t* GetProfilerWriteCounts();

    inline void SetHeatmapEnabled(bool enabled);
    [[nodiscard]] inline bool IsHeatmapEnabled() const;
    void ClearHeatmap();
    void DecayHeatmap(uint8_t amount);
    [[nodiscard]] inline uint8_t GetReadHeat(Word address) const;
    [[nodiscard]] inline uint8_t GetWriteHeat(Word address) const;

    inline void LogCDL(Word address, uint8_t flags);
    [[nodiscard]] inline uint8_t GetCDL(Word address) const;
    void ClearCDL();
    [[nodiscard]] const std::array<uint8_t, BUS_SIZE>& GetCDLMap() const;
    [[nodiscard]] std::array<uint8_t, BUS_SIZE>& GetCDLMap();

    [[nodiscard]] Word GetLastAddress() const { return lastAddress; }
    [[nodiscard]] Byte GetLastData() const { return lastData; }
    [[nodiscard]] bool GetLastRw() const { return lastRw; }
    void SetLastAccess(Word address, Byte data, bool rw) {
        lastAddress = address;
        lastData = data;
        lastRw = rw;
    }

    [[nodiscard]] const std::vector<DeviceRegistration>& GetRegisteredDevices() const;
    [[nodiscard]] std::vector<DeviceRegistration>& GetRegisteredDevices();
    void RebuildDeviceMap();

    [[nodiscard]] inline Byte* GetPageReadPtr(Word page) const noexcept;
    [[nodiscard]] inline Byte* GetPageWritePtr(Word page) const noexcept;

   private:
    static constexpr uint8_t kHookProfiling = 1U;
    static constexpr uint8_t kHookHeatmap = 2U;
    static constexpr uint8_t kHookWatchpoint = 4U;

    [[gnu::noinline, gnu::cold]] Byte ReadSlow(Word address);
    [[gnu::noinline, gnu::cold]] void WriteSlow(Word address, Byte data);

    alignas(kCacheLineSize) std::array<Byte*, kPageCount> pageReadMap{};
    alignas(kCacheLineSize) std::array<Byte*, kPageCount> pageWriteMap{};
    Hardware::BreakpointManager* watchpointTarget = nullptr;
    std::atomic<uint8_t> activeHooksMask{0};
    Word lastAddress = 0;
    Byte lastData = 0;
    bool lastRw = true;
    BusDeviceTable deviceTable;
    std::vector<DeviceRegistration> registeredDevices;
    BusTelemetry telemetry;
};

}  // namespace Hardware

namespace Hardware {

inline void Bus::LogCDL(Word address, uint8_t flags) { telemetry.LogCDL(address, flags); }

inline uint8_t Bus::GetCDL(Word address) const { return telemetry.GetCDL(address); }

inline const std::array<uint8_t, BUS_SIZE>& Bus::GetCDLMap() const { return telemetry.GetCDLMap(); }

inline std::array<uint8_t, BUS_SIZE>& Bus::GetCDLMap() { return telemetry.GetCDLMap(); }

inline void Bus::ClearCDL() { telemetry.ClearCDL(); }

inline void Bus::SetProfilingEnabled(bool enabled) {
    if (enabled) {
        telemetry.SetProfilingEnabled(true);
        activeHooksMask.fetch_or(kHookProfiling, std::memory_order_release);
    } else {
        activeHooksMask.fetch_and(static_cast<uint8_t>(~static_cast<unsigned>(kHookProfiling)),
                                  std::memory_order_release);
        telemetry.SetProfilingEnabled(false);
    }
}

inline void Bus::ClearProfiler() { telemetry.ClearProfiler(); }

inline uint32_t* Bus::GetProfilerCounts() { return telemetry.GetProfilerCounts(); }

inline uint32_t* Bus::GetProfilerReadCounts() { return telemetry.GetProfilerReadCounts(); }

inline uint32_t* Bus::GetProfilerWriteCounts() { return telemetry.GetProfilerWriteCounts(); }

inline void Bus::SetHeatmapEnabled(bool enabled) {
    if (enabled) {
        telemetry.SetHeatmapEnabled(true);
        activeHooksMask.fetch_or(kHookHeatmap, std::memory_order_release);
    } else {
        activeHooksMask.fetch_and(static_cast<uint8_t>(~static_cast<unsigned>(kHookHeatmap)),
                                  std::memory_order_release);
        telemetry.SetHeatmapEnabled(false);
    }
}

inline bool Bus::IsHeatmapEnabled() const { return telemetry.IsHeatmapEnabled(); }

inline void Bus::ClearHeatmap() { telemetry.ClearHeatmap(); }

inline void Bus::DecayHeatmap(uint8_t amount) { telemetry.DecayHeatmap(amount); }

inline uint8_t Bus::GetReadHeat(Word address) const { return telemetry.GetReadHeat(address); }

inline uint8_t Bus::GetWriteHeat(Word address) const { return telemetry.GetWriteHeat(address); }

inline bool Bus::HasActiveHooks() const noexcept {
    return activeHooksMask.load(std::memory_order_relaxed) != 0U;
}

template <bool Debug>
inline Byte Bus::Read(Word address) {
    if constexpr (Debug) {
        telemetry.LogRead(address);
    }
    Byte data = 0;

    if (Byte* memoryBase = pageReadMap[address >> 8]) [[likely]] {
        data = memoryBase[address & 0xFFU];
    } else {
        data = ReadSlow(address);
    }

    if constexpr (Debug) {
        lastAddress = address;
        lastData = data;
        lastRw = true;
    }

    return data;
}

inline Byte Bus::ReadDirect(Word address) const {
    if (Byte* memoryBase = pageReadMap[address >> 8]) [[likely]] {
        return memoryBase[address & 0xFFU];
    }
    const BusSlot slot = deviceTable.Resolve(address);
    if (slot.device != nullptr) {
        return slot.device->ReadDirect(slot.offset);
    }
    return 0;
}

template <bool Debug>
inline void Bus::Write(Word address, Byte data) {
    if constexpr (Debug) {
        telemetry.LogWrite(address);
    }

    if (Byte* memoryBase = pageWriteMap[address >> 8]) [[likely]] {
        memoryBase[address & 0xFFU] = data;
    } else {
        WriteSlow(address, data);
    }

    if constexpr (Debug) {
        lastAddress = address;
        lastData = data;
        lastRw = false;
        if (watchpointTarget != nullptr) {
            watchpointTarget->NotifyWrite(address, data);
        }
    }
}

inline void Bus::WriteDirect(Word address, Byte data) {
    if (Byte* memoryBase = pageWriteMap[address >> 8]) [[likely]] {
        memoryBase[address & 0xFFU] = data;
    } else {
        const BusSlot slot = deviceTable.Resolve(address);
        if (slot.device != nullptr) {
            slot.device->WriteDirect(slot.offset, data);
        }
    }
}

inline Byte* Bus::GetPageReadPtr(Word page) const noexcept { return pageReadMap[page]; }

inline Byte* Bus::GetPageWritePtr(Word page) const noexcept { return pageWriteMap[page]; }

inline Byte Bus::Read(Word address) {
    if (HasActiveHooks()) {
        return Read<true>(address);
    }
    return Read<false>(address);
}

inline void Bus::Write(Word address, Byte data) {
    if (HasActiveHooks()) {
        Write<true>(address, data);
    } else {
        Write<false>(address, data);
    }
}

}  // namespace Hardware
