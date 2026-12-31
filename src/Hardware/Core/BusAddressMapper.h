#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <vector>

#include "Hardware/Core/BusTelemetry.h"
#include "Hardware/Core/HardwareConstants.h"
#include "Hardware/Core/IBusDevice.h"

namespace Hardware {

struct DeviceRegistration {
    IBusDevice* device = nullptr;
    Word startAddress = 0;
    Word endAddress = 0;
    bool enabled = false;
    bool ignoreCollision = false;
    bool isVirtual = false;

    bool operator==(const DeviceRegistration&) const = default;
};

struct BusSlot {
    IBusDevice* device = nullptr;
    Word offset = 0;
};

class BusDeviceTable {
   public:
    static constexpr uint16_t kInvalidDevice = 0xFFFFU;
    static constexpr uint16_t kNoMixedPage = 0xFFFFU;

    struct CompactBusSlot {
        uint16_t deviceIdx = kInvalidDevice;
        Word offset = 0;
    };
    static_assert(sizeof(CompactBusSlot) == 4);

    struct PageDeviceEntry {
        IBusDevice* uniformDevice = nullptr;
        Word baseOffset = 0;
        uint16_t mixedIdx = kNoMixedPage;
    };

    void Clear() noexcept {
        pages.fill({});
        devicePointers.clear();
        mixedPages.clear();
    }

    [[nodiscard]] size_t GetMixedPageCount() const noexcept { return mixedPages.size(); }

    void BuildFromPages(const std::vector<DeviceRegistration>& devices,
                        std::array<Byte*, kPageCount>& pageReadMap,
                        std::array<Byte*, kPageCount>& pageWriteMap);

    [[nodiscard]] inline BusSlot Resolve(Word address) const noexcept {
        const auto& entry = pages[static_cast<size_t>(address) >> 8U];
        const auto pageOffset = static_cast<size_t>(address) & 0xFFU;
        if (entry.uniformDevice != nullptr) {
            return {entry.uniformDevice, static_cast<Word>(entry.baseOffset + pageOffset)};
        }
        if (entry.mixedIdx != kNoMixedPage) {
            const auto& slot = mixedPages[entry.mixedIdx][pageOffset];
            if (slot.deviceIdx != kInvalidDevice) {
                return {devicePointers[slot.deviceIdx], slot.offset};
            }
        }
        return {nullptr, 0};
    }

   private:
    std::array<PageDeviceEntry, kPageCount> pages{};
    std::vector<IBusDevice*> devicePointers;
    std::vector<std::array<CompactBusSlot, kPageSize>> mixedPages;
};

class BusAddressMapper {
   public:
    static void RebuildMaps(const std::vector<DeviceRegistration>& devices,
                            BusDeviceTable& deviceTable,
                            std::array<Byte*, kPageCount>& pageReadMap,
                            std::array<Byte*, kPageCount>& pageWriteMap);

    [[nodiscard]] static bool SaveLayout(std::ostream& out, const std::vector<DeviceRegistration>& devices);
    [[nodiscard]] static bool LoadLayout(std::istream& inStream, std::vector<DeviceRegistration>& devices);
};

}  // namespace Hardware
