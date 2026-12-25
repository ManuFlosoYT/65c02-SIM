#include "Hardware/Core/Emulator/BinaryFileWatcher.h"

#include "Hardware/Core/HardwarePlatform.h"

namespace Core {

bool BinaryFileWatcher::PollModified(std::string_view binPath, TimePoint& watchCheck) noexcept {
    if (!autoReloadRequested.load(std::memory_order_relaxed)) {
        return false;
    }
    return PollModified(binPath, watchCheck, std::chrono::high_resolution_clock::now());
}

bool BinaryFileWatcher::PollModified(std::string_view binPath, TimePoint& watchCheck, TimePoint now) noexcept {
    if (!autoReloadRequested.load(std::memory_order_relaxed)) {
        return false;
    }
    if (std::chrono::duration_cast<std::chrono::milliseconds>(now - watchCheck).count() < 500) {
        return false;
    }
    watchCheck = now;

    if (binPath.empty()) {
        return false;
    }

    const auto latestTime = Hardware::Platform::TryGetFileLastWriteTime(binPath);
    if (!latestTime) {
        return false;
    }

    const auto latestTicks = static_cast<int64_t>(latestTime->time_since_epoch().count());
    if (latestTicks > lastBinModificationTime.load(std::memory_order_relaxed)) {
        lastBinModificationTime.store(latestTicks, std::memory_order_relaxed);
        return true;
    }
    return false;
}

}  // namespace Core
