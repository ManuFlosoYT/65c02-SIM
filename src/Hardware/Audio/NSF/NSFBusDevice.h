#pragma once

#include "Hardware/Audio/NSF/NSFImageParser.h"
#include "Hardware/Audio/NSF/SimulatedNESAPU.h"
#include "Hardware/Core/IBusDevice.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <istream>
#include <ostream>
#include <string>
#include <vector>

namespace Hardware::NSF {

static constexpr uint16_t kSentinelAddr = 0x5FF0U;

class NSFBusDevice final : public IBusDevice {
public:
    NSFBusDevice();
    ~NSFBusDevice() override = default;
    NSFBusDevice(const NSFBusDevice&) = delete;
    NSFBusDevice& operator=(const NSFBusDevice&) = delete;
    NSFBusDevice(NSFBusDevice&&) = delete;
    NSFBusDevice& operator=(NSFBusDevice&&) = delete;

    void LoadImage(const ParsedNSFImage& img);
    Byte Read(Word address) override;
    void Write(Word address, Byte data) override;
    [[nodiscard]] std::string GetName() const override;
    bool SaveState(std::ostream& out) const override;
    bool LoadState(std::istream& inStream) override;

    [[nodiscard]] SimulatedNESAPU& GetAPU() noexcept { return apu_; }
    [[nodiscard]] const SimulatedNESAPU& GetAPU() const noexcept { return apu_; }
    [[nodiscard]] std::array<uint8_t, 0x0800>& GetNesRam() noexcept { return nesRam_; }

private:
    void UpdateRomBankPtr(size_t slot) noexcept;

    std::array<uint8_t, 0x0800> nesRam_{};
    std::array<uint8_t, 0x2000> wram_{};
    std::vector<uint8_t> bankData_;
    std::array<const uint8_t*, 8> romBankPtrs_{};
    std::array<int32_t, 2> wramBanks_{-1, -1};
    std::array<int32_t, 8> romBanks_{-1, -1, -1, -1, -1, -1, -1, -1};
    size_t numBanks_ = 0U;
    uint16_t flatBankBase_ = 0x8000U;
    SimulatedNESAPU apu_;
};

}  // namespace Hardware::NSF
