#pragma once

#include <functional>
#include <string>
#include <vector>

#include "Frontend/Compiler/CompilerFrontend.h"
#include "Frontend/GUI/IDEDocumentController.h"

namespace Control {
struct AppState;
class SessionController;
}  // namespace Control

namespace GUI {

class IDEPanel {
public:
    void Draw(Control::AppState& state,
              Control::SessionController& session,
              const std::function<void(const std::string&)>& onOpenMidiFile);

    [[nodiscard]] IDEDocumentStore& DocumentStore() noexcept { return docStore_; }
    [[nodiscard]] const IDEDocumentStore& DocumentStore() const noexcept { return docStore_; }

private:
    void RefreshDiagnosticsCache(const std::string& outputLog);
    void DrawToolbar(Control::AppState& state,
                     Control::SessionController& session,
                     const std::function<void(const std::string&)>& onOpenMidiFile);
    void DrawFileToolbar(Control::AppState& state,
                         const std::function<void(const std::string&)>& onOpenMidiFile);
    void DrawCompilerToolbar(Control::AppState& state, Control::SessionController& session);
    void DrawSDKLibrariesSidebar(Control::AppState& state, float height);
    void DrawTabsAndEditor(Control::AppState& state, float width, float height);
    void DrawBuildOutput(Control::AppState& state);

    void RequestOpenFile(Control::AppState& state,
                         const std::function<void(const std::string&)>& onOpenMidiFile);
    void RequestSaveFileAs(Control::AppState& state);

    IDEDocumentStore docStore_;
    std::string cachedOutputLog_;
    std::vector<CompilerFrontend::Diagnostic> cachedDiagnostics_;
};

}  // namespace GUI
