#include "Hardware/Core/BusAddressMapper.h"
#include "Hardware/Core/Logger.h"

#include <format>
#include <iostream>
#include <stdexcept>
#include <string>

namespace Hardware {

void BusAddressMapper::RebuildMaps(const std::vector<DeviceRegistration>& devices,
                                   std::array<BusSlot, BUS_SIZE>& deviceMap,
                                   std::array<Byte*, 256>& pageReadMap,
                                   std::array<Byte*, 256>& pageWriteMap) {
    deviceMap.fill({nullptr, 0});

    for (const auto& reg : devices) {
        if (reg.isVirtual) {
            continue;
        }
        if (reg.enabled && !reg.ignoreCollision) {
            for (int i = reg.startAddress; i <= static_cast<int>(reg.endAddress); ++i) {
                if (deviceMap[static_cast<size_t>(i)].device != nullptr) {
                    throw std::runtime_error(
                        "Memory collision detected during "
                        "RebuildDeviceMap for: " +
                        reg.device->GetName());
                }
                deviceMap[static_cast<size_t>(i)].device = reg.device;
                deviceMap[static_cast<size_t>(i)].offset = static_cast<Word>(i - reg.startAddress);
            }
        }
    }

    for (const auto& reg : devices) {
        if (reg.isVirtual) {
            continue;
        }
        if (reg.enabled && reg.ignoreCollision) {
            for (int i = reg.startAddress; i <= static_cast<int>(reg.endAddress); ++i) {
                deviceMap[static_cast<size_t>(i)].device = reg.device;
                deviceMap[static_cast<size_t>(i)].offset = static_cast<Word>(i - reg.startAddress);
            }
        }
    }

    for (size_t page = 0; page < 256; ++page) {
        pageReadMap[page] = nullptr;
        pageWriteMap[page] = nullptr;

        bool pageIsUniform = true;
        const size_t pageBase = page << 8U;
        IBusDevice* firstDevice = deviceMap[pageBase].device;
        if (firstDevice == nullptr || firstDevice->GetRawMemory() == nullptr) {
            pageIsUniform = false;
        } else {
            const Word expectedOffset = deviceMap[pageBase].offset;
            for (size_t i = 0; i < 256; ++i) {
                const size_t addr = pageBase | i;
                if (deviceMap[addr].device != firstDevice) {
                    pageIsUniform = false;
                    break;
                }
                if (deviceMap[addr].offset != expectedOffset + i) {
                    pageIsUniform = false;
                    break;
                }
            }
        }

        if (pageIsUniform) {
            Byte* rawPtr = firstDevice->GetRawMemory();
            const size_t devSize = firstDevice->GetRawMemorySize();
            const auto baseOffset = static_cast<size_t>(deviceMap[pageBase].offset);

            if (baseOffset >= devSize || (devSize - baseOffset) < 256) {
                throw std::runtime_error(std::format(
                    "Invalid memory mapping for device {}: page 0x{:02X} exceeds raw memory size (offset=0x{:04X}, size=0x{:04X})",
                    firstDevice->GetName(), page, baseOffset, devSize));
            }

            Byte* memoryBase = rawPtr + baseOffset;

            pageReadMap[page] = memoryBase;

            if (!firstDevice->IsReadOnly()) {
                pageWriteMap[page] = memoryBase;
            }
        }
    }
}

bool BusAddressMapper::SaveLayout(std::ostream& out, const std::vector<DeviceRegistration>& devices) {
    const auto deviceCount = static_cast<uint32_t>(devices.size());
    ISerializable::Serialize(out, deviceCount);

    for (const auto& reg : devices) {
        ISerializable::Serialize(out, reg.startAddress);
        ISerializable::Serialize(out, reg.endAddress);
        ISerializable::Serialize(out, reg.enabled);
        ISerializable::Serialize(out, reg.ignoreCollision);

        ISerializable::Serialize(out, reg.device->GetName());
    }
    return out.good();
}

bool BusAddressMapper::LoadLayout(std::istream& inStream, std::vector<DeviceRegistration>& devices) {
    uint32_t deviceCount = 0;
    ISerializable::Deserialize(inStream, deviceCount);

    for (uint32_t i = 0; i < deviceCount; ++i) {
        Word startAddress = 0;
        Word endAddress = 0;
        bool enabled = false;
        bool ignoreCollision = false;
        ISerializable::Deserialize(inStream, startAddress);
        ISerializable::Deserialize(inStream, endAddress);
        ISerializable::Deserialize(inStream, enabled);
        ISerializable::Deserialize(inStream, ignoreCollision);

        std::string name;
        ISerializable::Deserialize(inStream, name);

        if (i < devices.size()) {
            const auto& reg = devices.at(i);
            if (reg.device->GetName() != name || reg.startAddress != startAddress || reg.endAddress != endAddress) {
                Core::Logger::Error("Memory map mismatch! Savestate: {} [0x{:x}-0x{:x}], Current: {} [0x{:x}-0x{:x}]",
                                    name, startAddress, endAddress, reg.device->GetName(), reg.startAddress, reg.endAddress);
                return false;
            }
            devices.at(i).enabled = enabled;
            devices.at(i).ignoreCollision = ignoreCollision;
        } else {
            Core::Logger::Error("Memory map mismatch! Savestate has more devices ({}) than current configuration ({})",
                                deviceCount, devices.size());
            return false;
        }
    }

    if (deviceCount != devices.size()) {
        Core::Logger::Error("Memory map count mismatch! Savestate: {}, Current: {}",
                            deviceCount, devices.size());
        return false;
    }

    return inStream.good();
}

}  // namespace Hardware
