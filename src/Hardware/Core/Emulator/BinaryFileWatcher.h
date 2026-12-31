#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <string_view>

namespace Core {

class BinaryFileWatcher {
   public:
    using TimePoint = std::chrono::high_resolution_clock::time_point;

    BinaryFileWatcher() = default;

    void SetEnabled(bool enabled) noexcept { autoReloadRequested.store(enabled, std::memory_order_relaxed); }
    [[nodiscard]] bool IsEnabled() const noexcept { return autoReloadRequested.load(std::memory_order_relaxed); }

    void SetLastBinModificationTime(std::filesystem::file_time_type t) noexcept {
        lastBinModificationTime.store(static_cast<int64_t>(t.time_since_epoch().count()), std::memory_order_relaxed);
    }

    [[nodiscard]] bool PollModified(std::string_view binPath, TimePoint& watchCheck, TimePoint now) noexcept;

   private:
    std::atomic<int64_t> lastBinModificationTime{0};
    std::atomic<bool> autoReloadRequested{true};
};

}  // namespace Core
