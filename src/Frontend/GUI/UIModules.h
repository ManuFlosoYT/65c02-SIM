#pragma once

#include "Frontend/GUI/Layout/LayoutStrategy.h"

namespace Backend {
class IEmulatorBackend;
}  // namespace Backend

namespace Control {
struct CRTParams;
struct DebuggerState;
struct EmulationState;
struct IDEState;
struct PopupState;
struct RenderState;
struct ROMState;
struct ScriptState;
struct SDKState;
class BackendLifecycleController;
class RecordingController;
class RomCartridgeController;
class SettingsController;
class StorageScriptController;
}  // namespace Control

namespace GUI {

class ConsolePanel;
class ControlPanel;
class DebuggerHost;
class IDEPanel;
class LCDPanel;
class MIDIWorkspacePanel;
class RegistersPanel;
class ScriptConsolePanel;
class SIDViewerPanel;
class VideoRenderSurface;
class VRAMViewerPanel;
struct DebuggerContext;

struct WorkspacePanels {
    ControlPanel& controlPanel;
    RegistersPanel& registersPanel;
    LCDPanel& lcdPanel;
    VRAMViewerPanel& vramPanel;
    SIDViewerPanel& sidPanel;
    ConsolePanel& consolePanel;
    ScriptConsolePanel& scriptConsolePanel;
    DebuggerHost& debuggerHost;
    IDEPanel& ide;
    MIDIWorkspacePanel& midi;
    VideoRenderSurface& videoSurface;
};

struct WorkspaceContext {
    Backend::IEmulatorBackend* backend = nullptr;
    Control::ROMState& rom;
    Control::EmulationState& emulation;
    Control::ScriptState& script;
    Control::SDKState& sdk;
    Control::IDEState& ide;
    Control::RenderState& render;
    Control::CRTParams& crt;
    Control::DebuggerState& debugger;
    Control::PopupState& popups;
    Control::RomCartridgeController& romCartridge;
    Control::StorageScriptController& storage;
    Control::RecordingController& recording;
    Control::SettingsController& settings;
    Control::BackendLifecycleController& lifecycle;
    DebuggerContext& debuggerCtx;
};

}  // namespace GUI

namespace Frontend {

void DrawGUIWindows(GUI::WorkspaceContext& ctx,
                    GUI::WorkspacePanels& panels,
                    const GUI::ILayoutStrategy& layout,
                    const GUI::LayoutMetrics& metrics,
                    unsigned int windowFlags);

}  // namespace Frontend
