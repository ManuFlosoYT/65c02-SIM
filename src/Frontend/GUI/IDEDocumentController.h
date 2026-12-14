#pragma once

#include <TextEditor.h>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "Frontend/Compiler/CompilerFrontend.h"

namespace Control {
struct AppState;
}

namespace GUI {

struct IDETab {
    uint32_t id = 0;
    std::string title = "Untitled";
    std::string filePath;
    std::string code;
    TextEditor editor;
    bool isReadOnly = false;
    bool requestSelect = false;
};

class IDEDocumentStore {
public:
    [[nodiscard]] std::vector<IDETab>& Tabs() noexcept { return tabs_; }
    [[nodiscard]] const std::vector<IDETab>& Tabs() const noexcept { return tabs_; }
    [[nodiscard]] size_t ActiveTabIndex() const noexcept { return activeTabIndex_; }
    void SetActiveTabIndex(size_t index) noexcept { activeTabIndex_ = index; }

    [[nodiscard]] IDETab* ActiveEditableTab() noexcept;
    [[nodiscard]] const IDETab* ActiveEditableTab() const noexcept;
    [[nodiscard]] bool CanSaveActiveTab() const noexcept;
    [[nodiscard]] bool CanCompileActiveTab() const noexcept;

    void InitTabs(Control::AppState& state);
    void UpdateActiveTabLanguageDefinition(const Control::AppState& state);
    void OpenLibInTab(const std::string& lib);
    void InsertIncludeInActiveTab(Control::AppState& state, const std::string& lib);

    void OpenDocument(Control::AppState& state, const std::string& filePath, const std::string& content);
    bool SaveActiveDocument(Control::AppState& state, const std::string& filePath);
    void CreateNewTab(Control::AppState& state);
    void CloseTab(size_t index, Control::AppState& state);

    [[nodiscard]] std::optional<size_t> FindTabForDiagnostic(const CompilerFrontend::Diagnostic& diag) const;
    void ApplyDiagnosticsToTabs(const std::vector<CompilerFrontend::Diagnostic>& diags);
    void JumpToDiagnostic(const CompilerFrontend::Diagnostic& diag);

    static std::string GetSanitizedTabCode(IDETab& tab);
    static TextEditor::LanguageDefinition GetMOSLanguageDefinition();
    static void SetEditorText(TextEditor& editor, const std::string& text);

private:
    std::vector<IDETab> tabs_;
    size_t activeTabIndex_ = 0;
    uint32_t nextTabId_ = 1;
    bool initialized_ = false;
};

}  // namespace GUI
