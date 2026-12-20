#include "Hardware/Audio/NSF/NSFBusDevice.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <istream>
#include <ostream>
#include <string>

namespace Hardware::NSF {

void NSFBusDevice::LoadImage(const ParsedNSFImage& img) {
    nesRam_.fill(0U);
    wram_.fill(0U);
    flatMemory_.fill(0U);
    wramBanks_ = {-1, -1};
    romBanks_ = {-1, -1, -1, -1, -1, -1, -1, -1};
    apu_.Reset();

    const size_t maxFlatCopy = std::min<size_t>(img.payload.size(), 0x10000U - img.loadAddr);
    std::copy_n(img.payload.data(), maxFlatCopy, flatMemory_.data() + img.loadAddr);

    if (img.loadAddr >= 0x6000U && img.loadAddr < 0x8000U) {
        const size_t wramOffset = img.loadAddr - 0x6000U;
        const size_t maxWramCopy = std::min<size_t>(img.payload.size(), 0x2000U - wramOffset);
        std::copy_n(img.payload.data(), maxWramCopy, wram_.data() + wramOffset);
    }

    const size_t padding = static_cast<size_t>(img.loadAddr & 0x0FFFU);
    const size_t totalPadded = padding + img.payload.size();
    const size_t numBanks = std::max<size_t>(1U, (totalPadded + 0x0FFFU) / 0x1000U);
    banks_.assign(numBanks, std::array<uint8_t, 0x1000>{});
    for (size_t i = 0; i < img.payload.size(); ++i) {
        const size_t pos = padding + i;
        banks_[pos >> 12U][pos & 0x0FFFU] = img.payload[i];
    }

    if (img.hasExplicitBanks) {
        for (size_t slot = 0; slot < 8U; ++slot) {
            romBanks_[slot] = static_cast<int32_t>(img.bankswitchInit[slot]);
        }
    }
}

Byte NSFBusDevice::Read(Word address) {
    if (address < 0x2000U) {
        return nesRam_[address & 0x07FFU];
    }
    if (address == 0x4015U) {
        return apu_.ReadStatus();
    }
    if (address == kSentinelAddr) {
        return 0x4CU;
    }
    if (address == kSentinelAddr + 1U) {
        return static_cast<uint8_t>(kSentinelAddr & 0xFFU);
    }
    if (address == kSentinelAddr + 2U) {
        return static_cast<uint8_t>((kSentinelAddr >> 8U) & 0xFFU);
    }
    if (address >= 0x5FF6U && address <= 0x5FF7U) {
        const int32_t b = wramBanks_[address - 0x5FF6U];
        return static_cast<Byte>(b >= 0 ? b : 0);
    }
    if (address >= 0x5FF8U && address <= 0x5FFFU) {
        const int32_t b = romBanks_[address - 0x5FF8U];
        return static_cast<Byte>(b >= 0 ? b : 0);
    }
    if (address >= 0x6000U && address < 0x8000U) {
        const size_t slot = (address - 0x6000U) >> 12U;
        const int32_t bankIdx = wramBanks_[slot];
        if (bankIdx >= 0 && static_cast<size_t>(bankIdx) < banks_.size()) {
            return banks_[static_cast<size_t>(bankIdx)][address & 0x0FFFU];
        }
        return wram_[address - 0x6000U];
    }
    if (address >= 0x8000U) {
        const size_t slot = (address - 0x8000U) >> 12U;
        const int32_t bankIdx = romBanks_[slot];
        if (bankIdx >= 0 && static_cast<size_t>(bankIdx) < banks_.size()) {
            return banks_[static_cast<size_t>(bankIdx)][address & 0x0FFFU];
        }
        return flatMemory_[address];
    }
    return flatMemory_[address];
}

void NSFBusDevice::Write(Word address, Byte data) {
    if (address < 0x2000U) {
        nesRam_[address & 0x07FFU] = data;
        return;
    }
    if (address >= 0x4000U && address <= 0x4017U) {
        apu_.WriteRegister(address, data);
        return;
    }
    if (address >= 0x5FF6U && address <= 0x5FF7U) {
        wramBanks_[address - 0x5FF6U] = static_cast<int32_t>(data);
        return;
    }
    if (address >= 0x5FF8U && address <= 0x5FFFU) {
        romBanks_[address - 0x5FF8U] = static_cast<int32_t>(data);
        return;
    }
    if (address >= 0x6000U && address < 0x8000U) {
        const size_t slot = (address - 0x6000U) >> 12U;
        const int32_t bankIdx = wramBanks_[slot];
        if (bankIdx >= 0 && static_cast<size_t>(bankIdx) < banks_.size()) {
            banks_[static_cast<size_t>(bankIdx)][address & 0x0FFFU] = data;
        }
        wram_[address - 0x6000U] = data;
    }
}

std::string NSFBusDevice::GetName() const {
    return "NSFBusDevice";
}

bool NSFBusDevice::SaveState(std::ostream& out) const {
    return out.good();
}

bool NSFBusDevice::LoadState(std::istream& inStream) {
    return inStream.good();
}

}  // namespace Hardware::NSF
