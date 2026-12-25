#pragma once
#include <cstddef>
#include "Hardware/Core/IBusDevice.h"
#include "Hardware/Memory/AlignedMemoryBuffer.h"

namespace Hardware {

class ROM final : public IBusDevice {
   public:
    explicit ROM(size_t size = 0x8000);
    ~ROM() override = default;
    ROM(const ROM&) = delete;
    ROM& operator=(const ROM&) = delete;
    ROM(ROM&&) = delete;
    ROM& operator=(ROM&&) = delete;

    inline Byte Read(Word address) noexcept override;
    inline void Write(Word address, Byte value) noexcept override;
    [[nodiscard]] std::string GetName() const override;
    void Reset() override;
    bool SaveState(std::ostream& out) const override;
    bool LoadState(std::istream& inputStream) override;

    Byte* GetRawMemory() override { return buffer.Data(); }
    [[nodiscard]] size_t GetRawMemorySize() const override { return buffer.Size(); }
    [[nodiscard]] bool IsReadOnly() const override { return true; }

    inline void WriteDirect(Word address, Byte value) noexcept override;

   private:
    AlignedMemoryBuffer buffer;
};

}  // namespace Hardware

inline Hardware::Byte Hardware::ROM::Read(Word address) noexcept {
    return buffer.Read(address);
}

inline void Hardware::ROM::Write(Word /*address*/, Byte /*value*/) noexcept {}

inline void Hardware::ROM::WriteDirect(Word address, Byte value) noexcept {
    buffer.Write(address, value);
}

inline std::string Hardware::ROM::GetName() const { return "ROM"; }
inline void Hardware::ROM::Reset() {}
