#pragma once

#include <functional>
#include <string>
#include <string_view>

#include "Hardware/Core/Emulator/RewindHistoryBuffer.h"
#include "Hardware/Core/Emulator/SavestateFormat.h"

namespace Core {

struct HardwareRig;
class EmulationEngine;

class SavestateManager {
   public:
    using SnapshotDelta = Core::SnapshotDelta;

    SavestateManager(HardwareRig& rig, EmulationEngine& engine, std::function<void()> onResetHardware);
    ~SavestateManager() = default;

    SavestateManager(const SavestateManager&) = delete;
    SavestateManager& operator=(const SavestateManager&) = delete;
    SavestateManager(SavestateManager&&) = delete;
    SavestateManager& operator=(SavestateManager&&) = delete;

    bool SaveState(std::string_view filename);
    bool LoadState(std::string_view filename, bool forceLoad = false);

    void Rewind();
    [[nodiscard]] bool CanRewind() const noexcept { return rewindHistory.CanRewind(); }
    void StepBack() { Rewind(); }

    [[nodiscard]] SavestateLoadResult GetLastLoadResult() const noexcept { return lastLoadResult; }
    [[nodiscard]] const std::string& GetLastLoadVersion() const noexcept { return lastLoadVersion; }

    void SetRewindSnapshotsEnabled(bool enabled) { rewindHistory.SetEnabled(enabled); }
    [[nodiscard]] bool IsRewindSnapshotsEnabled() const noexcept { return rewindHistory.IsEnabled(); }
    void ClearRewindBuffer() { rewindHistory.Clear(); }

    void SaveStateToBuffer();
    void CapturePreStepSnapshot();
    void OnSliceStep();

   private:
    void CaptureSnapshot(bool preStep);

    HardwareRig& rig;
    EmulationEngine& engine;
    std::function<void()> onResetHardware;

    SavestateLoadResult lastLoadResult = SavestateLoadResult::Success;
    std::string lastLoadVersion;
    std::string scratchBuffer;

    RewindHistoryBuffer rewindHistory;
};

}  // namespace Core
