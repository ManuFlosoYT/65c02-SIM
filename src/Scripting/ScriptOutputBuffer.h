#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>

namespace Hardware {

class ScriptOutputBuffer {
public:
    static constexpr size_t kMaxOutputLines = 1000;

    void Append(const std::string& text);
    [[nodiscard]] std::deque<std::string> Snapshot() const;
    bool CopySnapshotIfChanged(uint64_t& lastVersion, std::deque<std::string>& out) const;
    void Clear();
    void SetMirrorToStdout(bool enabled) noexcept;
    [[nodiscard]] bool IsMirroringToStdout() const noexcept;

private:
    std::deque<std::string> outputQueue_;
    mutable std::mutex outputMutex_;
    std::atomic<uint64_t> version_{0};
    std::atomic<bool> mirrorToStdout_{false};
};

} // namespace Hardware
