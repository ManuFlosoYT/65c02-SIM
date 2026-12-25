#include "Hardware/Core/Bus.h"

namespace Hardware {

Bus::Bus() { Init(); }

void Bus::Init() {
    pageReadMap.fill(nullptr);
    pageWriteMap.fill(nullptr);
    watchpointTarget = nullptr;
    uint8_t mask = 0;
    if (telemetry.IsProfilingEnabled()) {
        mask |= kHookProfiling;
    }
    if (telemetry.IsHeatmapEnabled()) {
        mask |= kHookHeatmap;
    }
    activeHooksMask.store(mask, std::memory_order_release);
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

void Bus::RegisterDevice(Word startAddress, Word endAddress, IBusDevice* device, bool enabled, bool ignoreCollision,
                         bool rebuild) {
    registeredDevices.push_back({device, startAddress, endAddress, enabled, ignoreCollision, false});
    if (rebuild) {
        RebuildDeviceMap();
    }
}

void Bus::RegisterVirtualDevice(IBusDevice* device, bool enabled) {
    registeredDevices.push_back({device, 0, 0, enabled, false, true});
}

const std::vector<DeviceRegistration>& Bus::GetRegisteredDevices() const { return registeredDevices; }
std::vector<DeviceRegistration>& Bus::GetRegisteredDevices() { return registeredDevices; }

Byte Bus::ReadSlow(Word address) {
    const BusSlot slot = deviceTable.Resolve(address);
    if (slot.device != nullptr) {
        return slot.device->Read(slot.offset);
    }
    return 0;
}

void Bus::WriteSlow(Word address, Byte data) {
    const BusSlot slot = deviceTable.Resolve(address);
    if (slot.device != nullptr) {
        slot.device->Write(slot.offset, data);
    }
}

void Bus::RebuildDeviceMap() {
    BusAddressMapper::RebuildMaps(registeredDevices, deviceTable, pageReadMap, pageWriteMap);
}

}  // namespace Hardware
