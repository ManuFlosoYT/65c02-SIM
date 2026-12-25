#include "Hardware/Core/LogicAnalyzer.h"

#include <algorithm>

namespace Hardware {

void LogicAnalyzer::EnsureAllocated() noexcept {
    if (!buffer) {
        try {
            buffer = std::make_unique<std::array<LogicSample, BUFFER_SIZE>>();
        } catch (...) {
            // Leave buffer null on OOM; RecordSample checks before writing
        }
    }
}

size_t LogicAnalyzer::GetCount() const noexcept {
    const uint64_t total = writeIndex.load(std::memory_order_acquire);
    return total > BUFFER_SIZE ? BUFFER_SIZE : static_cast<size_t>(total);
}

LogicSample LogicAnalyzer::GetSample(size_t reverseOffset) const noexcept {
    const uint64_t total = writeIndex.load(std::memory_order_acquire);
    if (total == 0 || !buffer) {
        return {};
    }
    if (reverseOffset >= BUFFER_SIZE || reverseOffset >= total) {
        reverseOffset = (total > BUFFER_SIZE ? BUFFER_SIZE - 1 : static_cast<size_t>(total - 1));
    }
    const uint64_t target = total - 1 - reverseOffset;
    return (*buffer)[target & (BUFFER_SIZE - 1)];
}

LogicSample LogicAnalyzer::GetSampleByIndex(uint64_t absoluteIndex) const noexcept {
    if (!buffer) {
        return {};
    }
    return (*buffer)[absoluteIndex & (BUFFER_SIZE - 1)];
}

size_t LogicAnalyzer::CopyRecentSamples(std::span<LogicSample> out, uint64_t& outWriteIdx) const noexcept {
    const uint64_t total = writeIndex.load(std::memory_order_acquire);
    outWriteIdx = total;
    const size_t available = total > BUFFER_SIZE ? BUFFER_SIZE : static_cast<size_t>(total);
    const size_t count = std::min(available, out.size());
    if (count == 0 || !buffer) {
        return 0;
    }
    const size_t startIdx = static_cast<size_t>((total - count) & (BUFFER_SIZE - 1));
    const size_t firstPart = std::min(count, BUFFER_SIZE - startIdx);
    std::copy_n(buffer->data() + startIdx, firstPart, out.data());
    if (count > firstPart) {
        std::copy_n(buffer->data(), count - firstPart, out.data() + firstPart);
    }
    return count;
}

}  // namespace Hardware

