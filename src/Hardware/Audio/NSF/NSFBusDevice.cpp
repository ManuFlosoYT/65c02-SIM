#include "Hardware/Audio/NSF/NSFBusDevice.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <istream>
#include <ostream>
#include <string>

namespace Hardware::NSF {

namespace {

constexpr size_t kBankSize = 0x1000U;
constexpr std::array<uint8_t, kBankSize> kZeroBank{};

}  // namespace

NSFBusDevice::NSFBusDevice() {
    romBankPtrs_.fill(kZeroBank.data());
}

void NSFBusDevice::UpdateRomBankPtr(size_t slot) noexcept {
    const int32_t bankIdx = romBanks_[slot];
    if (bankIdx >= 0) {
        const auto idx = static_cast<size_t>(bankIdx);
        romBankPtrs_[slot] = (idx < numBanks_) ? (bankData_.data() + (idx << 12U)) : kZeroBank.data();
        return;
    }
    const size_t slotAddr = 0x8000U + (slot << 12U);
    if (slotAddr >= flatBankBase_) {
        const size_t idx = (slotAddr - flatBankBase_) >> 12U;
        if (idx < numBanks_) {
            romBankPtrs_[slot] = bankData_.data() + (idx << 12U);
            return;
        }
    }
    romBankPtrs_[slot] = kZeroBank.data();
}

void NSFBusDevice::LoadImage(const ParsedNSFImage& img) {
    nesRam_.fill(0U);
    wram_.fill(0U);
    wramBanks_ = {-1, -1};
    romBanks_ = {-1, -1, -1, -1, -1, -1, -1, -1};
    flatBankBase_ = static_cast<uint16_t>(img.loadAddr & 0xF000U);
    apu_.Reset();

    if (img.loadAddr >= 0x6000U && img.loadAddr < 0x8000U) {
        const size_t wramOffset = img.loadAddr - 0x6000U;
        const size_t maxWramCopy = std::min<size_t>(img.payload.size(), 0x2000U - wramOffset);
        std::copy_n(img.payload.data(), maxWramCopy, wram_.data() + wramOffset);
    }

    const size_t padding = static_cast<size_t>(img.loadAddr & 0x0FFFU);
    const size_t totalPadded = padding + img.payload.size();
    numBanks_ = std::max<size_t>(1U, (totalPadded + 0x0FFFU) / kBankSize);
    bankData_.assign(numBanks_ * kBankSize, 0U);
    std::copy_n(img.payload.data(), img.payload.size(), bankData_.data() + padding);

    if (img.hasExplicitBanks) {
        for (size_t slot = 0; slot < 8U; ++slot) {
            romBanks_[slot] = static_cast<int32_t>(img.bankswitchInit[slot]);
        }
    }
    for (size_t slot = 0; slot < 8U; ++slot) {
        UpdateRomBankPtr(slot);
    }
}

Byte NSFBusDevice::Read(Word address) {
    if (address >= 0x8000U) [[likely]] {
        return romBankPtrs_[(address - 0x8000U) >> 12U][address & 0x0FFFU];
    }
    if (address < 0x2000U) {
        return nesRam_[address & 0x07FFU];
    }
    if (address >= 0x6000U) {
        const size_t slot = (address - 0x6000U) >> 12U;
        const int32_t bankIdx = wramBanks_[slot];
        if (bankIdx >= 0 && static_cast<size_t>(bankIdx) < numBanks_) {
            return bankData_[(static_cast<size_t>(bankIdx) << 12U) | (address & 0x0FFFU)];
        }
        return wram_[address - 0x6000U];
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
    return 0U;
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
        const auto slot = static_cast<size_t>(address - 0x5FF8U);
        romBanks_[slot] = static_cast<int32_t>(data);
        UpdateRomBankPtr(slot);
        return;
    }
    if (address >= 0x6000U && address < 0x8000U) {
        const size_t slot = (address - 0x6000U) >> 12U;
        const int32_t bankIdx = wramBanks_[slot];
        if (bankIdx >= 0 && static_cast<size_t>(bankIdx) < numBanks_) {
            bankData_[(static_cast<size_t>(bankIdx) << 12U) | (address & 0x0FFFU)] = data;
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
