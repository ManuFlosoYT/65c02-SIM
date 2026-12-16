#include "Scripting/ScriptOutputBuffer.h"

#include "Hardware/Core/Logger.h"

namespace Hardware {

void ScriptOutputBuffer::Append(const std::string& text) {
    if (mirrorToStdout_.load(std::memory_order_relaxed)) {
        Core::Logger::Info("{}", text);
    }
    std::lock_guard<std::mutex> lock(outputMutex_);
    if (outputQueue_.size() >= kMaxOutputLines) {
        outputQueue_.pop_front();
    }
    outputQueue_.emplace_back(text);
}

std::deque<std::string> ScriptOutputBuffer::Snapshot() const {
    std::lock_guard<std::mutex> lock(outputMutex_);
    return outputQueue_;
}

void ScriptOutputBuffer::Clear() {
    std::lock_guard<std::mutex> lock(outputMutex_);
    outputQueue_.clear();
}

void ScriptOutputBuffer::SetMirrorToStdout(bool enabled) noexcept {
    mirrorToStdout_.store(enabled, std::memory_order_relaxed);
}

bool ScriptOutputBuffer::IsMirroringToStdout() const noexcept {
    return mirrorToStdout_.load(std::memory_order_relaxed);
}

} // namespace Hardware
