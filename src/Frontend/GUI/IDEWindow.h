#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "Frontend/Compiler/CompilerTypes.h"
#include "Frontend/GUI/IDEDocumentController.h"

namespace Backend {
class IEmulatorBackend;
}

namespace Control {
struct EmulationState;
enum class IDEMode : std::uint8_t;
struct IDEState;
struct ROMState;
class RomCartridgeController;
class StorageScriptController;
}  // namespace Control

namespace GUI {

class IDEPanel {
public:
    void ToggleOpen(Control::IDEState& ide);
    void InvalidateLibraryCache() noexcept;

    void Draw(Backend::IEmulatorBackend* backend,
              Control::IDEState& ide,
              Control::ROMState& rom,
              Control::EmulationState& emulation,
              float uiScale,
              Control::RomCartridgeController& romCartridge,
              Control::StorageScriptController& storage,
              const std::function<void(const std::string&)>& onOpenMidiFile);

    [[nodiscard]] IDEDocumentStore& DocumentStore() noexcept { return docStore_; }
    [[nodiscard]] const IDEDocumentStore& DocumentStore() const noexcept { return docStore_; }

private:
    struct CachedOutputLine {
        enum class Kind : std::uint8_t { Normal, Diagnostic, Error, Success };
        std::string text;
        std::string selectableLabel;
        std::string tooltipText;
        Kind kind = Kind::Normal;
        std::optional<size_t> diagnosticIndex;
    };

    void RefreshOutputCache(const std::string& outputLog);
    [[nodiscard]] const std::vector<std::string>& GetCachedLibraries(Control::IDEMode mode);
    [[nodiscard]] bool PrepareAndSaveForCompile(Control::IDEState& ide);
    void ApplyBuildDiagnostics(const std::vector<Diagnostic>& diagnostics, bool jumpOnErrors);

    void DrawToolbar(Backend::IEmulatorBackend* backend,
                     Control::IDEState& ide,
                     Control::ROMState& rom,
                     Control::EmulationState& emulation,
                     Control::RomCartridgeController& romCartridge,
                     Control::StorageScriptController& storage,
                     const std::function<void(const std::string&)>& onOpenMidiFile);
    void DrawFileToolbar(Control::IDEState& ide,
                         const std::function<void(const std::string&)>& onOpenMidiFile);
    void DrawCompilerToolbar(Backend::IEmulatorBackend* backend,
                             Control::IDEState& ide,
                             Control::ROMState& rom,
                             Control::EmulationState& emulation,
                             Control::RomCartridgeController& romCartridge,
                             Control::StorageScriptController& storage);
    void DrawSDKLibrariesSidebar(Control::IDEState& ide, float uiScale, float height);
    void DrawTabsAndEditor(Backend::IEmulatorBackend* backend,
                           Control::IDEState& ide,
                           const Control::ROMState& rom,
                           float width,
                           float height);
    void DrawBuildOutput(Control::IDEState& ide);

    void RequestOpenFile(Control::IDEState& ide,
                         const std::function<void(const std::string&)>& onOpenMidiFile);
    void RequestSaveFileAs(Control::IDEState& ide);

    IDEDocumentStore docStore_;
    std::optional<Control::IDEMode> cachedLibsMode_;
    std::vector<std::string> availableLibraries_;
    std::string cachedOutputLog_;
    std::vector<Diagnostic> cachedDiagnostics_;
    std::vector<CachedOutputLine> cachedOutputLines_;
    uint32_t lastTooltipTabId_ = 0;
    uint32_t lastSyncedTabId_ = 0;
    const Backend::IEmulatorBackend* lastTooltipBackend_ = nullptr;
    const Control::ROMState* lastTooltipRom_ = nullptr;
};

}  // namespace GUI
