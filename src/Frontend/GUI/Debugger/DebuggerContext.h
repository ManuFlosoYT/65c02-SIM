#pragma once

namespace Backend {
class IEmulatorBackend;
}  // namespace Backend

namespace Control {
struct CRTParams;
struct DebuggerState;
struct EmulationState;
struct PopupState;
struct ROMState;
struct ScriptState;
class BackendLifecycleController;
class RomCartridgeController;
class SettingsController;
class StorageScriptController;
}  // namespace Control

namespace GUI {

struct DebuggerContext {
    Backend::IEmulatorBackend* backend = nullptr;
    Control::ROMState& rom;
    Control::EmulationState& emulation;
    Control::CRTParams& crt;
    Control::DebuggerState& debugger;
    Control::PopupState& popups;
    Control::ScriptState& script;
    Control::BackendLifecycleController& lifecycle;
    Control::RomCartridgeController& romCartridge;
    Control::StorageScriptController& storage;
    Control::SettingsController& settings;
    float uiScale = 1.0F;
};

}  // namespace GUI
