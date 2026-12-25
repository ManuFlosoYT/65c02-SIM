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
    version_.fetch_add(1, std::memory_order_release);
}

std::deque<std::string> ScriptOutputBuffer::Snapshot() const {
    std::lock_guard<std::mutex> lock(outputMutex_);
    return outputQueue_;
}

bool ScriptOutputBuffer::CopySnapshotIfChanged(uint64_t& lastVersion, std::deque<std::string>& out) const {
    const uint64_t current = version_.load(std::memory_order_acquire);
    if (current == lastVersion) {
        return false;
    }
    std::lock_guard<std::mutex> lock(outputMutex_);
    lastVersion = version_.load(std::memory_order_acquire);
    out = outputQueue_;
    return true;
}

void ScriptOutputBuffer::Clear() {
    std::lock_guard<std::mutex> lock(outputMutex_);
    outputQueue_.clear();
    version_.fetch_add(1, std::memory_order_release);
}

void ScriptOutputBuffer::SetMirrorToStdout(bool enabled) noexcept {
    mirrorToStdout_.store(enabled, std::memory_order_relaxed);
}

bool ScriptOutputBuffer::IsMirroringToStdout() const noexcept {
    return mirrorToStdout_.load(std::memory_order_relaxed);
}

} // namespace Hardware
