#include "Hardware/Memory/ROM.h"

namespace Hardware {

ROM::ROM(size_t size) : buffer(size) {}

bool ROM::SaveState(std::ostream& out) const {
    return buffer.SaveState(out);
}

bool ROM::LoadState(std::istream& inputStream) {
    return buffer.LoadState(inputStream);
}

}  // namespace Hardware
