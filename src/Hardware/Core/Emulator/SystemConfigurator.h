#pragma once

namespace Core {

struct DeviceConfig;
struct HardwareRig;
class EmulationEngine;
class SavestateManager;

class SystemConfigurator {
   public:
    static void SetupHardware(HardwareRig& rig, EmulationEngine* engine = nullptr,
                              SavestateManager* savestateManager = nullptr);
    static bool RegisterCartridgeLayout(HardwareRig& rig);
    static void RegisterDefaultLayout(HardwareRig& rig);
    static void RegisterCartridgeDevice(HardwareRig& rig, const DeviceConfig& dev, bool& sdCustomMapped);
    static void ResetHardwareDevices(HardwareRig& rig);
    static void LoadCartridgeVRAMIfPresent(HardwareRig& rig);
    static void MountSDCardIfPresent(HardwareRig& rig);
};

}  // namespace Core
