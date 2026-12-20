#include "Hardware/Core/Bus.h"

namespace Hardware {

Bus::Bus() { Init(); }

void Bus::Init() {
    deviceMap.fill({nullptr, 0});
    pageReadMap.fill(nullptr);
    pageWriteMap.fill(nullptr);
    hasWriteHooks = false;
    watchpointTarget = nullptr;
    ClearCDL();
    ClearHeatmap();
    RebuildDeviceMap();
}

void Bus::ClearDevices() {
    registeredDevices.clear();
    RebuildDeviceMap();
}

bool Bus::SaveState(std::ostream& out) const {
    return BusAddressMapper::SaveLayout(out, registeredDevices);
}

bool Bus::LoadState(std::istream& inStream) {
    if (!BusAddressMapper::LoadLayout(inStream, registeredDevices)) {
        return false;
    }

    RebuildDeviceMap();

    return inStream.good();
}

void Bus::RegisterDevice(Word startAddress, Word endAddress, IBusDevice* device, bool enabled, bool ignoreCollision) {
    registeredDevices.push_back({device, startAddress, endAddress, enabled, ignoreCollision, false});
    RebuildDeviceMap();
}

void Bus::RegisterVirtualDevice(IBusDevice* device, bool enabled) {
    registeredDevices.push_back({device, 0, 0, enabled, false, true});
}

const std::vector<DeviceRegistration>& Bus::GetRegisteredDevices() const { return registeredDevices; }
std::vector<DeviceRegistration>& Bus::GetRegisteredDevices() { return registeredDevices; }

void Bus::RebuildDeviceMap() {
    BusAddressMapper::RebuildMaps(registeredDevices, deviceMap, pageReadMap, pageWriteMap);
}

}  // namespace Hardware
