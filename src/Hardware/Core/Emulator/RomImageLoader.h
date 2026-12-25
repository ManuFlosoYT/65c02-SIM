#pragma once

#include <cstdint>
#include <functional>
#include <span>
#include <string>

namespace Core {

struct HardwareRig;
class BinaryFileWatcher;

class RomImageLoader {
   public:
    static bool LoadFromFile(HardwareRig& rig, const std::string& binPath, std::string& errorMsg,
                             BinaryFileWatcher& watcher, const std::function<void()>& setupHardware);

    static bool LoadFromMemory(HardwareRig& rig, std::span<const uint8_t> data, const std::string& name,
                               std::string& errorMsg, BinaryFileWatcher& watcher,
                               const std::function<void()>& setupHardware);
};

}  // namespace Core
