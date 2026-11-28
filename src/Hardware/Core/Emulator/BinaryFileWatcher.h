#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>

namespace Core {

class Emulator;

class BinaryFileWatcher {
public:
    BinaryFileWatcher() = default;

    void SetEnabled(bool enabled) noexcept { autoReloadRequested.store(enabled, std::memory_order_relaxed); }
    [[nodiscard]] bool IsEnabled() const noexcept { return autoReloadRequested.load(std::memory_order_relaxed); }

    void SetLastBinModificationTime(std::filesystem::file_time_type t) noexcept {
        lastBinModificationTime.store(static_cast<int64_t>(t.time_since_epoch().count()), std::memory_order_relaxed);
    }
    [[nodiscard]] std::filesystem::file_time_type GetLastBinModificationTime() const noexcept {
        return std::filesystem::file_time_type{std::filesystem::file_time_type::duration{
            static_cast<std::filesystem::file_time_type::rep>(lastBinModificationTime.load(std::memory_order_relaxed))}};
    }

    void CheckAutoReload(Emulator& emulator);
    void CheckAutoReload(Emulator& emulator, std::chrono::high_resolution_clock::time_point& lastWatchCheck);
    void CheckAutoReload(Emulator& emulator, std::chrono::high_resolution_clock::time_point& lastWatchCheck,
                         std::chrono::high_resolution_clock::time_point now);

private:
    std::atomic<int64_t> lastBinModificationTime{0};
    std::chrono::high_resolution_clock::time_point lastWatchCheck{std::chrono::high_resolution_clock::now()};
    std::atomic<bool> autoReloadRequested{true};
};

}  // namespace Core
