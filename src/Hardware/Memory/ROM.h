#pragma once
#include <cstddef>
#include <cstring>
#include <memory>
#include <new>

#include "Hardware/Core/IBusDevice.h"

namespace Hardware {

class ROM final : public IBusDevice {
   public:
    ROM(size_t size = 0x8000);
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

    Byte* GetRawMemory() override { return data.get(); }
    [[nodiscard]] size_t GetRawMemorySize() const override { return dataSize; }
    [[nodiscard]] bool IsReadOnly() const override { return true; }

    inline void WriteDirect(Word address, Byte value) noexcept override;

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
};

}  // namespace Hardware

inline Hardware::Byte Hardware::ROM::Read(Word address) noexcept {
    if (address < dataSize) [[likely]] {
        return data[address];
    }
    return 0;
}

inline void Hardware::ROM::Write(Word /*address*/, Byte /*value*/) noexcept {}

inline void Hardware::ROM::WriteDirect(Word address, Byte value) noexcept {
    if (address < dataSize) [[likely]] {
        data[address] = value;
    }
}

inline std::string Hardware::ROM::GetName() const { return "ROM"; }
inline void Hardware::ROM::Reset() {}
