#include "Hardware/Memory/MemoryPatternInitializer.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <random>

namespace Hardware {

void MemoryPatternInitializer::FillZero(std::span<uint8_t> memory) {
    std::ranges::fill(memory, 0);
}

void MemoryPatternInitializer::FillRandom(std::span<uint8_t> memory) {
    std::mt19937 rng{std::random_device{}()};
    size_t i = 0;
    const size_t n = memory.size();
    for (; i + sizeof(uint32_t) <= n; i += sizeof(uint32_t)) {
        const uint32_t val = rng();
        std::memcpy(&memory[i], &val, sizeof(val));
    }
    if (i < n) {
        const uint32_t val = rng();
        std::memcpy(&memory[i], &val, n - i);
    }
}

void MemoryPatternInitializer::Initialize(std::span<uint8_t> memory, bool powerOnPattern) {
    if (!powerOnPattern) {
        FillZero(memory);
    } else {
        FillRandom(memory);
    }
}

}  // namespace Hardware
