#include "Hardware/Core/Emulator/BinaryFileWatcher.h"

namespace Core {

bool BinaryFileWatcher::PollModified(std::string_view /*binPath*/, TimePoint& /*watchCheck*/) noexcept {
    return false;
}

bool BinaryFileWatcher::PollModified(std::string_view /*binPath*/, TimePoint& /*watchCheck*/, TimePoint /*now*/) noexcept {
    return false;
}

}  // namespace Core
