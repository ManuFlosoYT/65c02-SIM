#pragma once
#include <cstddef>
#include <cstring>
#include <memory>
#include <new>

#include "Hardware/Core/IBusDevice.h"

namespace Hardware {

class RAM final : public IBusDevice {
   public:
    RAM(size_t size = 0x8000);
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

    Byte* GetRawMemory() override { return data.get(); }
    [[nodiscard]] size_t GetRawMemorySize() const override { return dataSize; }

   private:
    struct AlignedDeleter {
        void operator()(Byte* ptr) const noexcept {
            ::operator delete(ptr, std::align_val_t{64});
        }
    };

    static std::unique_ptr<Byte[], AlignedDeleter> AllocateAligned(size_t size) {
        if (size == 0) {
            return nullptr;
        }
        void* raw = ::operator new(size, std::align_val_t{64});
        std::memset(raw, 0, size);
        return std::unique_ptr<Byte[], AlignedDeleter>(static_cast<Byte*>(raw));
    }

    std::unique_ptr<Byte[], AlignedDeleter> data;
    size_t dataSize = 0;
    bool powerOnPattern = false;
};

}  // namespace Hardware

inline Hardware::Byte Hardware::RAM::Read(Word address) noexcept {
    if (address < dataSize) [[likely]] {
        return data[address];
    }
    return 0;
}

inline void Hardware::RAM::Write(Word address, Byte value) noexcept {
    if (address < dataSize) [[likely]] {
        data[address] = value;
    }
}

inline std::string Hardware::RAM::GetName() const { return "RAM"; }
