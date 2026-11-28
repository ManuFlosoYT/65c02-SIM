#include "Hardware/Memory/RAM.h"
#include "Hardware/Memory/MemoryPatternInitializer.h"

#include <bit>
#include <span>

namespace Hardware {

RAM::RAM(size_t size) : data(AllocateAligned(size)), dataSize(size) {}

void RAM::Reset() {
    MemoryPatternInitializer::Initialize(std::span<uint8_t>(data.get(), dataSize), powerOnPattern);
}

bool RAM::SaveState(std::ostream& out) const {
    auto sz = static_cast<uint32_t>(dataSize);
    ISerializable::Serialize(out, sz);
    if (dataSize > 0) {
        out.write(std::bit_cast<const char*>(data.get()), static_cast<std::streamsize>(dataSize));
    }
    return out.good();
}

bool RAM::LoadState(std::istream& inputStream) {
    uint32_t sz = 0;
    ISerializable::Deserialize(inputStream, sz);
    if (sz <= 0x10000 && sz > 0 && sz != dataSize) {
        data = AllocateAligned(sz);
        dataSize = sz;
    }
    if (dataSize > 0) {
        inputStream.read(std::bit_cast<char*>(data.get()), static_cast<std::streamsize>(dataSize));
    }
    return inputStream.good();
}

}  // namespace Hardware
