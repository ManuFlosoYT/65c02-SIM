#include "Hardware/Core/Emulator/BinaryFileWatcher.h"
#include "Hardware/Core/Emulator/Emulator.h"
#include "Hardware/Core/Logger.h"

#include <string>
#include <system_error>

namespace Core {

void BinaryFileWatcher::CheckAutoReload(Emulator& emulator) {
    CheckAutoReload(emulator, lastWatchCheck);
}

void BinaryFileWatcher::CheckAutoReload(Emulator& emulator, std::chrono::high_resolution_clock::time_point& watchCheck) {
    if (!autoReloadRequested.load(std::memory_order_relaxed)) {
        return;
    }
    CheckAutoReload(emulator, watchCheck, std::chrono::high_resolution_clock::now());
}

void BinaryFileWatcher::CheckAutoReload(Emulator& emulator, std::chrono::high_resolution_clock::time_point& watchCheck,
                                        std::chrono::high_resolution_clock::time_point now) {
#ifndef TARGET_WASM
    using namespace std::chrono;
    if (!autoReloadRequested.load(std::memory_order_relaxed)) {
        return;
    }
    if (duration_cast<milliseconds>(now - watchCheck).count() < 500) {
        return;
    }
    watchCheck = now;

    const std::string binPath = emulator.GetCurrentBinPath();
    if (binPath.empty()) {
        return;
    }

    std::error_code ec;
    const auto latestTime = std::filesystem::last_write_time(binPath, ec);
    if (ec) {
        return;
    }

    const auto latestTicks = static_cast<int64_t>(latestTime.time_since_epoch().count());
    if (latestTicks > lastBinModificationTime.load(std::memory_order_relaxed)) {
        std::string errorMsg;
        Core::Logger::Info("Auto-reloading: {}", binPath);
        if (!emulator.Init(binPath, errorMsg)) {
            Core::Logger::Error("Auto-reload failed: {}", errorMsg);
        }
    }
#else
    (void)emulator;
    (void)watchCheck;
    (void)now;
#endif
}

}  // namespace Core
