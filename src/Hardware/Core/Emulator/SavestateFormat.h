#pragma once

#include <cstdint>
#include <functional>
#include <iosfwd>
#include <span>
#include <string>
#include <string_view>

namespace Hardware {
class ISerializable;
}

namespace Core {

struct HardwareRig;

enum class SavestateLoadResult : std::uint8_t {
    Success,
    HashMismatch,
    VersionMismatch,
    StructuralError,
    GenericError
};

class SavestateFormat {
   public:
    static bool SaveFile(std::string_view filename,
                         std::span<Hardware::ISerializable* const> components,
                         const HardwareRig& rig,
                         int targetIps,
                         bool autoReload);

    static bool LoadFile(std::string_view filename,
                         bool forceLoad,
                         std::span<Hardware::ISerializable* const> components,
                         HardwareRig& rig,
                         int& outTargetIps,
                         bool& outAutoReload,
                         SavestateLoadResult& outLoadResult,
                         std::string& outLoadVersion,
                         const std::function<void()>& onResetHardware);

    static bool SaveToBuffer(std::string& target,
                             std::span<Hardware::ISerializable* const> components,
                             const HardwareRig& rig,
                             int targetIps,
                             bool autoReload);

    static bool LoadFromBuffer(std::span<char> buffer,
                               std::span<Hardware::ISerializable* const> components,
                               HardwareRig& rig,
                               int& outTargetIps,
                               bool& outAutoReload);

    static bool SaveRewindBuffer(std::string& target,
                                 const HardwareRig& rig,
                                 int targetIps,
                                 bool autoReload);

    static bool LoadRewindBuffer(std::span<char> buffer,
                                 HardwareRig& rig,
                                 int& outTargetIps,
                                 bool& outAutoReload);

    static void SaveInternalState(std::ostream& stateStream,
                                  const HardwareRig& rig,
                                  int targetIps,
                                  bool autoReload);

    static bool LoadInternalState(std::istream& stateStream,
                                  HardwareRig& rig,
                                  int& outTargetIps,
                                  bool& outAutoReload);
};

}  // namespace Core
