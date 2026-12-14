#include "Frontend/Control/ConfigWatcher.h"

#include <chrono>

#include "Backend/IEmulatorBackend.h"

namespace Control {

namespace {

struct WatcherState {
    std::filesystem::file_time_type lastModifiedTime{};
    std::chrono::high_resolution_clock::time_point lastWatchCheck{};
};

WatcherState& GetWatcherState() {
    static WatcherState state;
    return state;
}

}  // namespace

void ConfigWatcher::SetAutoReload(Backend::IEmulatorBackend* backend, bool enabled) {
    if (backend != nullptr) {
        backend->SetAutoReload(enabled);
    }
}

bool ConfigWatcher::CheckFileModified(const std::filesystem::path& path) {
    auto& state = GetWatcherState();
    using namespace std::chrono;
    const auto now = high_resolution_clock::now();
    if (duration_cast<milliseconds>(now - state.lastWatchCheck).count() < 500) {
        return false;
    }
    state.lastWatchCheck = now;

    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        return false;
    }

    const auto latestTime = std::filesystem::last_write_time(path, ec);
    if (!ec && latestTime > state.lastModifiedTime) {
        state.lastModifiedTime = latestTime;
        return true;
    }
    return false;
}

void ConfigWatcher::UpdateFileTimestamp(const std::filesystem::path& path) {
    std::error_code ec;
    const auto lwt = std::filesystem::last_write_time(path, ec);
    if (!ec) {
        GetWatcherState().lastModifiedTime = lwt;
    }
}

}  // namespace Control
