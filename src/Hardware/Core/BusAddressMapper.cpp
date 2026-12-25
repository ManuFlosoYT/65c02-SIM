#include "Hardware/Core/BusAddressMapper.h"
#include "Hardware/Core/Logger.h"

#include <algorithm>
#include <format>
#include <iostream>
#include <stdexcept>
#include <string>

namespace Hardware {

void BusDeviceTable::BuildFromPages(const std::vector<DeviceRegistration>& devices,
                                    std::array<Byte*, 256>& pageReadMap,
                                    std::array<Byte*, 256>& pageWriteMap) {
    Clear();

    auto findOrAddDevice = [this](IBusDevice* device) -> uint16_t {
        for (size_t idx = 0; idx < devicePointers.size(); ++idx) {
            if (devicePointers[idx] == device) {
                return static_cast<uint16_t>(idx);
            }
        }
        if (devicePointers.size() >= kInvalidDevice) {
            throw std::runtime_error("Too many bus devices for compact device table");
        }
        const auto newIdx = static_cast<uint16_t>(devicePointers.size());
        devicePointers.push_back(device);
        return newIdx;
    };

    for (size_t page = 0; page < 256; ++page) {
        pageReadMap[page] = nullptr;
        pageWriteMap[page] = nullptr;

        const size_t pageStart = page << 8U;
        const size_t pageEnd = pageStart + 0xFFU;
        std::array<BusSlot, 256> pageSlots{};

        for (const auto& reg : devices) {
            if (reg.isVirtual || !reg.enabled || reg.ignoreCollision) {
                continue;
            }
            const auto regStart = static_cast<size_t>(reg.startAddress);
            const auto regEnd = static_cast<size_t>(reg.endAddress);
            if (regEnd < pageStart || regStart > pageEnd) {
                continue;
            }
            const size_t lo = std::max(pageStart, regStart);
            const size_t hi = std::min(pageEnd, regEnd);
            for (size_t addr = lo; addr <= hi; ++addr) {
                auto& slot = pageSlots[addr - pageStart];
                if (slot.device != nullptr) {
                    throw std::runtime_error(
                        "Memory collision detected during "
                        "RebuildDeviceMap for: " +
                        reg.device->GetName());
                }
                slot.device = reg.device;
                slot.offset = static_cast<Word>(addr - regStart);
            }
        }

        for (const auto& reg : devices) {
            if (reg.isVirtual || !reg.enabled || !reg.ignoreCollision) {
                continue;
            }
            const auto regStart = static_cast<size_t>(reg.startAddress);
            const auto regEnd = static_cast<size_t>(reg.endAddress);
            if (regEnd < pageStart || regStart > pageEnd) {
                continue;
            }
            const size_t lo = std::max(pageStart, regStart);
            const size_t hi = std::min(pageEnd, regEnd);
            for (size_t addr = lo; addr <= hi; ++addr) {
                auto& slot = pageSlots[addr - pageStart];
                slot.device = reg.device;
                slot.offset = static_cast<Word>(addr - regStart);
            }
        }

        bool anyMapped = false;
        for (const auto& slot : pageSlots) {
            if (slot.device != nullptr) {
                anyMapped = true;
                break;
            }
        }
        if (!anyMapped) {
            continue;
        }

        bool pageIsUniform = true;
        IBusDevice* firstDevice = pageSlots[0].device;
        const Word expectedOffset = pageSlots[0].offset;
        if (firstDevice == nullptr) {
            pageIsUniform = false;
        } else {
            for (size_t i = 1; i < 256; ++i) {
                if (pageSlots[i].device != firstDevice ||
                    pageSlots[i].offset != static_cast<size_t>(expectedOffset) + i) {
                    pageIsUniform = false;
                    break;
                }
            }
        }

        if (pageIsUniform) {
            pages[page].uniformDevice = firstDevice;
            pages[page].baseOffset = expectedOffset;

            Byte* rawPtr = firstDevice->GetRawMemory();
            if (rawPtr != nullptr) {
                const size_t devSize = firstDevice->GetRawMemorySize();
                const auto baseOffset = static_cast<size_t>(expectedOffset);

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
        } else {
            const auto mixedIdx = static_cast<uint16_t>(mixedPages.size());
            auto& mixed = mixedPages.emplace_back();
            for (size_t i = 0; i < 256; ++i) {
                if (pageSlots[i].device != nullptr) {
                    mixed[i] = {findOrAddDevice(pageSlots[i].device), pageSlots[i].offset};
                }
            }
            pages[page].mixedIdx = mixedIdx;
        }
    }
}

void BusAddressMapper::RebuildMaps(const std::vector<DeviceRegistration>& devices,
                                   BusDeviceTable& deviceTable,
                                   std::array<Byte*, 256>& pageReadMap,
                                   std::array<Byte*, 256>& pageWriteMap) {
    deviceTable.BuildFromPages(devices, pageReadMap, pageWriteMap);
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
