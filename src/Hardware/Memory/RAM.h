#pragma once
#include <cstddef>
#include "Hardware/Core/IBusDevice.h"
#include "Hardware/Memory/AlignedMemoryBuffer.h"

namespace Hardware {

class RAM final : public IBusDevice {
   public:
    explicit RAM(size_t size = 0x8000);
    ~RAM() override = default;
    RAM(const RAM&) = delete;
    RAM& operator=(const RAM&) = delete;
    RAM(RAM&&) = delete;
    RAM& operator=(RAM&&) = delete;

    inline Byte Read(Word address) noexcept override;
    inline void Write(Word address, Byte value) noexcept override;
    [[nodiscard]] std::string GetName() const override;
    void Reset() override;
    void SetPowerOnPattern(bool enabled) { powerOnPattern = enabled; }
    [[nodiscard]] bool IsPowerOnPattern() const { return powerOnPattern; }
    bool SaveState(std::ostream& out) const override;
    bool LoadState(std::istream& inputStream) override;

    Byte* GetRawMemory() override { return buffer.Data(); }
    [[nodiscard]] size_t GetRawMemorySize() const override { return buffer.Size(); }

   private:
    AlignedMemoryBuffer buffer;
    bool powerOnPattern = false;
};

}  // namespace Hardware

inline Hardware::Byte Hardware::RAM::Read(Word address) noexcept {
    return buffer.Read(address);
}

inline void Hardware::RAM::Write(Word address, Byte value) noexcept {
    buffer.Write(address, value);
}

inline std::string Hardware::RAM::GetName() const { return "RAM"; }
