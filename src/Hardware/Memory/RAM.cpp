#include "Hardware/Memory/RAM.h"
#include "Hardware/Memory/MemoryPatternInitializer.h"

namespace Hardware {

RAM::RAM(size_t size) : buffer(size) {}

void RAM::Reset() {
    MemoryPatternInitializer::Initialize(buffer.Span(), powerOnPattern);
}

bool RAM::SaveState(std::ostream& out) const {
    return buffer.SaveState(out);
}

bool RAM::LoadState(std::istream& inputStream) {
    return buffer.LoadState(inputStream);
}

}  // namespace Hardware
