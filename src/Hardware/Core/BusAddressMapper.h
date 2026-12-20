#pragma once

#include <array>
#include <iosfwd>
#include <vector>

#include "Hardware/Core/BusTelemetry.h"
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

class BusAddressMapper {
   public:
    static void RebuildMaps(const std::vector<DeviceRegistration>& devices,
                            std::array<BusSlot, BUS_SIZE>& deviceMap,
                            std::array<Byte*, 256>& pageReadMap,
                            std::array<Byte*, 256>& pageWriteMap);

    [[nodiscard]] static bool SaveLayout(std::ostream& out, const std::vector<DeviceRegistration>& devices);
    [[nodiscard]] static bool LoadLayout(std::istream& inStream, std::vector<DeviceRegistration>& devices);
};

}  // namespace Hardware
