#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <memory>
#include <new>
#include <span>
#include <utility>

#include "Hardware/Core/HardwareConstants.h"
#include "Hardware/Core/ISerializable.h"

namespace Hardware {

class AlignedMemoryBuffer {
   public:
    using Byte = uint8_t;
    using Word = uint16_t;

    explicit AlignedMemoryBuffer(size_t size = 0)
        : data(AllocateAligned(size)), dataSize(size) {}
    ~AlignedMemoryBuffer() = default;
    AlignedMemoryBuffer(const AlignedMemoryBuffer&) = delete;
    AlignedMemoryBuffer& operator=(const AlignedMemoryBuffer&) = delete;
    AlignedMemoryBuffer(AlignedMemoryBuffer&& other) noexcept
        : data(std::move(other.data)), dataSize(other.dataSize) {
        other.dataSize = 0;
    }
    AlignedMemoryBuffer& operator=(AlignedMemoryBuffer&& other) noexcept {
        if (this != &other) {
            data = std::move(other.data);
            dataSize = other.dataSize;
            other.dataSize = 0;
        }
        return *this;
    }

    [[nodiscard]] Byte* Data() noexcept { return data.get(); }
    [[nodiscard]] const Byte* Data() const noexcept { return data.get(); }
    [[nodiscard]] size_t Size() const noexcept { return dataSize; }
    [[nodiscard]] std::span<Byte> Span() noexcept { return {data.get(), dataSize}; }
    [[nodiscard]] std::span<const Byte> Span() const noexcept { return {data.get(), dataSize}; }

    [[nodiscard]] Byte Read(Word address) const noexcept {
        if (address < dataSize) [[likely]] {
            return data[address];
        }
        return 0;
    }

    void Write(Word address, Byte value) noexcept {
        if (address < dataSize) [[likely]] {
            data[address] = value;
        }
    }

    [[nodiscard]] bool SaveState(std::ostream& out) const {
        const auto sz = static_cast<uint32_t>(dataSize);
        ISerializable::Serialize(out, sz);
        if (dataSize > 0) {
            out.write(std::bit_cast<const char*>(data.get()), static_cast<std::streamsize>(dataSize));
        }
        return out.good();
    }

    [[nodiscard]] bool LoadState(std::istream& inStream) {
        uint32_t sz = 0;
        ISerializable::Deserialize(inStream, sz);
        if (sz <= kBusSize && sz > 0 && sz != dataSize) {
            data = AllocateAligned(sz);
            dataSize = sz;
        }
        if (dataSize > 0) {
            inStream.read(std::bit_cast<char*>(data.get()), static_cast<std::streamsize>(dataSize));
        }
        return inStream.good();
    }

   private:
    struct AlignedDeleter {
        void operator()(Byte* ptr) const noexcept {
            ::operator delete(ptr, std::align_val_t{kCacheLineSize});
        }
    };

    [[nodiscard]] static std::unique_ptr<Byte[], AlignedDeleter> AllocateAligned(size_t size) {
        if (size == 0) {
            return nullptr;
        }
        void* raw = ::operator new(size, std::align_val_t{kCacheLineSize});
        std::memset(raw, 0, size);
        return std::unique_ptr<Byte[], AlignedDeleter>(static_cast<Byte*>(raw));
    }

    std::unique_ptr<Byte[], AlignedDeleter> data;
    size_t dataSize = 0;
};

}  // namespace Hardware
