#pragma once

#include <atomic>
#include <cstddef>
#include <deque>
#include <mutex>
#include <string>

namespace Hardware {

class ScriptOutputBuffer {
public:
    static constexpr size_t kMaxOutputLines = 1000;

    void Append(const std::string& text);
    [[nodiscard]] std::deque<std::string> Snapshot() const;
    void Clear();
    void SetMirrorToStdout(bool enabled) noexcept;
    [[nodiscard]] bool IsMirroringToStdout() const noexcept;

private:
    std::deque<std::string> outputQueue_;
    mutable std::mutex outputMutex_;
    std::atomic<bool> mirrorToStdout_{false};
};

} // namespace Hardware
