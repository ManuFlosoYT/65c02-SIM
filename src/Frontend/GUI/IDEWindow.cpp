#include "Frontend/GUI/IDEWindow.h"

#include <imgui.h>
#include <cfloat>
#include <format>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "Frontend/Control/AppState.h"
#include "Frontend/Control/SDKManager.h"
#include "Frontend/Control/SessionController.h"
#include "Frontend/GUI/IDEBuildDeployer.h"
#include "Frontend/GUI/SourceHoverInspector.h"
#include "Frontend/Platform/PlatformCapabilities.h"
#include "Frontend/Platform/PlatformFileTransfer.h"

namespace GUI {

namespace {

void ShowHoveredTooltip(std::string_view text, ImGuiHoveredFlags flags = ImGuiHoveredFlags_None) {
    if (ImGui::IsItemHovered(flags)) {
        ImGui::BeginTooltip();
        ImGui::TextUnformatted(text.data(), text.data() + text.size());
        ImGui::EndTooltip();
    }
}

}  // namespace

void IDEPanel::RefreshDiagnosticsCache(const std::string& outputLog) {
    if (outputLog == cachedOutputLog_) {
        return;
    }
    cachedOutputLog_ = outputLog;
    if (cachedOutputLog_.empty()) {
        cachedDiagnostics_.clear();
    } else {
        cachedDiagnostics_ = CompilerFrontend::ParseDiagnostics(cachedOutputLog_);
    }
}

void IDEPanel::RequestOpenFile(Control::AppState& state,
                               const std::function<void(const std::string&)>& onOpenMidiFile) {
    Frontend::Platform::OpenFile(
        Frontend::Platform::FileDialogRequest{
            .key = "IDE_OpenFile",
            .title = "Open Source File",
            .nativeFilters = ".c,.s,.asm,.mid,.midi,.*",
            .webAccept = ".c,.s,.asm,.mid,.midi",
            .defaultPath = ".",
        },
        [this, &state, onOpenMidiFile](const Frontend::Platform::PickedFile& picked) {
            if (picked.pathOrName.ends_with(".mid") || picked.pathOrName.ends_with(".midi")) {
                if (onOpenMidiFile) {
                    onOpenMidiFile(picked.pathOrName);
                }
                state.ide.mode = Control::IDEMode::MIDI;
                return;
            }
            if (picked.isInMemory) {
                const std::string content(picked.bytes.begin(), picked.bytes.end());
                docStore_.OpenDocument(state, picked.pathOrName, content);
                return;
            }
            std::ifstream fileIn(picked.pathOrName);
            if (fileIn) {
                std::ostringstream stringStream;
                stringStream << fileIn.rdbuf();
                docStore_.OpenDocument(state, picked.pathOrName, stringStream.str());
            } else {
                state.ide.outputLog = "Failed to open " + picked.pathOrName;
            }
        });
}

void IDEPanel::RequestSaveFileAs(Control::AppState& state) {
    Frontend::Platform::SaveFile(
        Frontend::Platform::FileDialogRequest{
            .key = "IDE_SaveFile",
            .title = "Save File As",
            .nativeFilters = ".c,.s,.asm,.*",
            .defaultPath = ".",
            .showOverwriteConfirmation = true,
        },
        [this, &state](const std::string& filePath) {
            docStore_.SaveActiveDocument(state, filePath);
        });
}

void IDEPanel::DrawSDKLibrariesSidebar(Control::AppState& state, float height) {
    ImGui::BeginChild("##IDELibsSidebar", ImVec2(170.0F * state.render.uiScale, height), true);
    ImGui::TextUnformatted("SDK Libraries");
    ImGui::Separator();

    const std::vector<std::string> libs = Control::SDKManager::GetAvailableLibraries(state.ide.mode);
    const auto& tabs = docStore_.Tabs();
    const size_t activeIndex = docStore_.ActiveTabIndex();

    for (const auto& lib : libs) {
        const bool isSelected = (activeIndex < tabs.size() && tabs.at(activeIndex).title == lib);

        if (ImGui::Selectable(lib.c_str(), isSelected)) {
            docStore_.OpenLibInTab(lib);
        }

        if (ImGui::BeginPopupContextItem()) {
            const std::string menuLabel = "Include \"" + lib + "\"";
            if (ImGui::MenuItem(menuLabel.c_str())) {
                docStore_.InsertIncludeInActiveTab(state, lib);
            }
            ImGui::EndPopup();
        }
    }

    ImGui::EndChild();
}

void IDEPanel::DrawTabsAndEditor(Control::AppState& state, float width, float height) {
    ImGui::BeginChild("##EditorChild", ImVec2(width, height), false);

    auto& tabs = docStore_.Tabs();
    if (ImGui::BeginTabBar("##IDETabs", ImGuiTabBarFlags_AutoSelectNewTabs | ImGuiTabBarFlags_Reorderable)) {
        std::optional<size_t> tabToClose;

        for (size_t i = 0; i < tabs.size(); ++i) {
            auto& tab = tabs.at(i);
            ImGuiTabItemFlags flags = ImGuiTabItemFlags_None;
            if (tab.requestSelect) {
                flags |= ImGuiTabItemFlags_SetSelected;
                tab.requestSelect = false;
            }

            bool open = true;
            const std::string tabLabel =
                tab.title + (tab.isReadOnly ? " (read-only)" : "") + "###Tab_" + std::to_string(tab.id);
            if (ImGui::BeginTabItem(tabLabel.c_str(), &open, flags)) {
                docStore_.SetActiveTabIndex(i);
                tab.editor.SetTooltipCallback([&state](const std::string& word) {
                    return SourceHoverInspector::InspectWord(state.backend.get(), state.rom.symbols, word);
                });
                tab.editor.Render("##CodeEditor", ImVec2(0.0F, height - 35.0F));

                if (tab.editor.IsTextChanged()) {
                    IDEDocumentStore::GetSanitizedTabCode(tab);
                    if (!tab.isReadOnly) {
                        state.ide.code = tab.code;
                    }
                }

                if (!tab.isReadOnly) {
                    state.ide.currentFilePath = tab.filePath;
                    state.ide.code = tab.code;
                }

                ImGui::EndTabItem();
            }

            if (!open) {
                tabToClose = i;
            }
        }

        if (ImGui::TabItemButton("+", ImGuiTabItemFlags_Trailing | ImGuiTabItemFlags_NoTooltip)) {
            docStore_.CreateNewTab(state);
        }

        ImGui::EndTabBar();

        if (tabToClose.has_value() && tabToClose.value() < tabs.size()) {
            docStore_.CloseTab(tabToClose.value(), state);
        }
    }

    if (tabs.empty()) {
        ImGui::Spacing();
        ImGui::TextDisabled("No file open. Click '+' or 'Open File' to start editing.");
    }

    ImGui::EndChild();
}

void IDEPanel::DrawFileToolbar(Control::AppState& state,
                               const std::function<void(const std::string&)>& onOpenMidiFile) {
    if (ImGui::Button("Open File")) {
        RequestOpenFile(state, onOpenMidiFile);
    }
    ShowHoveredTooltip("Open source code or MIDI file");

    ImGui::SameLine();
    const bool canSave = docStore_.CanSaveActiveTab();

    ImGui::BeginDisabled(!canSave);
    if (ImGui::Button("Save")) {
        if (state.ide.currentFilePath.empty()) {
            RequestSaveFileAs(state);
        } else {
            docStore_.SaveActiveDocument(state, state.ide.currentFilePath);
        }
    }
    ShowHoveredTooltip(canSave ? "Save current file to disk" : "Active file is read-only or no file is open",
                       ImGuiHoveredFlags_AllowWhenDisabled);

    ImGui::SameLine();
    if (ImGui::Button("Save As")) {
        RequestSaveFileAs(state);
    }
    ShowHoveredTooltip(canSave ? "Save current file with a new filename" : "Active file is read-only or no file is open",
                       ImGuiHoveredFlags_AllowWhenDisabled);
    ImGui::EndDisabled();

    ImGui::SameLine();
    ImGui::TextUnformatted("|");
    ImGui::SameLine();

    if (docStore_.Tabs().empty()) {
        ImGui::TextUnformatted("File: (None)");
    } else if (!state.ide.currentFilePath.empty()) {
        const std::string label = "File: " + state.ide.currentFilePath;
        ImGui::TextUnformatted(label.c_str());
    } else {
        ImGui::TextUnformatted("File: (Unsaved)");
    }
}

void IDEPanel::DrawCompilerToolbar(Control::AppState& state, Control::SessionController& session) {
    const bool isC = (state.ide.mode == Control::IDEMode::C);
    const bool isAsm = (state.ide.mode == Control::IDEMode::ASM);
    const bool isMicroDOS = (state.ide.mode == Control::IDEMode::MicroDOS);

    if (ImGui::RadioButton("C", isC)) {
        state.ide.mode = Control::IDEMode::C;
        docStore_.UpdateActiveTabLanguageDefinition(state);
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("ASM", isAsm)) {
        state.ide.mode = Control::IDEMode::ASM;
        docStore_.UpdateActiveTabLanguageDefinition(state);
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("MicroDOS (C)", isMicroDOS)) {
        state.ide.mode = Control::IDEMode::MicroDOS;
        docStore_.UpdateActiveTabLanguageDefinition(state);
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("MIDI", state.ide.mode == Control::IDEMode::MIDI)) {
        state.ide.mode = Control::IDEMode::MIDI;
    }

    ImGui::SameLine();
    ImGui::Spacing();
    ImGui::SameLine();

    const bool canCompile = docStore_.CanCompileActiveTab();

    ImGui::BeginDisabled(!canCompile);
    if (ImGui::Button("Compile & Run")) {
        (void)IDEBuildService::CompileAndRun(state, session, docStore_);
    }
    ShowHoveredTooltip(canCompile ? "Compile source code and run on simulator" : "Active tab is read-only or empty",
                       ImGuiHoveredFlags_AllowWhenDisabled);

    ImGui::SameLine();
    if (ImGui::Button("Compile & Export")) {
        const auto prep = IDEBuildService::CompileForExport(state, docStore_);
        if (prep.has_value()) {
            const bool isMicroDosApp = prep.value();
            Frontend::Platform::SaveFile(
                Frontend::Platform::FileDialogRequest{
                    .key = isMicroDosApp ? "IDE_ExportAppDlg" : "IDE_ExportBinDlg",
                    .title = isMicroDosApp ? "Export MicroDOS App As" : "Export Binary As",
                    .nativeFilters = isMicroDosApp ? ".app" : ".bin",
                    .defaultPath = ".",
                    .showOverwriteConfirmation = true,
                },
                [&state, isMicroDosApp](const std::string& exportPath) {
                    const auto exportRes = IDEBuildService::ExportArtifact(state, exportPath, isMicroDosApp);
                    if (exportRes.has_value()) {
                        state.ide.outputLog += "\n" + exportRes.value();
                    } else {
                        state.ide.outputLog += "\n" + exportRes.error();
                    }
                    state.ide.exportBinary.clear();
                });
        }
    }
    ShowHoveredTooltip(canCompile ? "Compile source code and export binary ROM" : "Active tab is read-only or empty",
                       ImGuiHoveredFlags_AllowWhenDisabled);
    ImGui::EndDisabled();
}

void IDEPanel::DrawToolbar(Control::AppState& state,
                           Control::SessionController& session,
                           const std::function<void(const std::string&)>& onOpenMidiFile) {
    DrawFileToolbar(state, onOpenMidiFile);
    ImGui::Separator();
    DrawCompilerToolbar(state, session);
}

void IDEPanel::DrawBuildOutput(Control::AppState& state) {
    RefreshDiagnosticsCache(state.ide.outputLog);

    ImGui::TextUnformatted("Build Output:");
    ImGui::SameLine();
    if (ImGui::SmallButton("Clear")) {
        state.ide.outputLog.clear();
        RefreshDiagnosticsCache(state.ide.outputLog);
        docStore_.ApplyDiagnosticsToTabs({});
    }

    if (ImGui::BeginChild("##BuildOutputChild", ImVec2(-FLT_MIN, -FLT_MIN), true,
                          ImGuiWindowFlags_HorizontalScrollbar)) {
        if (state.ide.outputLog.empty()) {
            ImGui::TextDisabled("No build output.");
        } else {
            std::istringstream stream(state.ide.outputLog);
            std::string line;
            int lineIndex = 0;

            while (std::getline(stream, line)) {
                if (!line.empty() && line.back() == '\r') {
                    line.pop_back();
                }
                if (line.empty()) {
                    ImGui::Spacing();
                    continue;
                }

                const CompilerFrontend::Diagnostic* matchedDiag = nullptr;
                for (const auto& diag : cachedDiagnostics_) {
                    if (diag.line > 0 && !diag.message.empty() && line.find(diag.message) != std::string::npos) {
                        matchedDiag = &diag;
                        break;
                    }
                }

                if (matchedDiag != nullptr) {
                    const ImVec4 color = matchedDiag->isError ? ImVec4(1.0F, 0.4F, 0.4F, 1.0F)
                                                              : ImVec4(1.0F, 0.85F, 0.3F, 1.0F);
                    ImGui::PushStyleColor(ImGuiCol_Text, color);
                    const std::string selectableLabel = line + "##diag_" + std::to_string(lineIndex);
                    if (ImGui::Selectable(selectableLabel.c_str(), false)) {
                        docStore_.JumpToDiagnostic(*matchedDiag);
                    }
                    ImGui::PopStyleColor();
                    ShowHoveredTooltip(std::format("Click to jump to {}:{}", matchedDiag->file, matchedDiag->line));
                } else if (line.find(": error:") != std::string::npos || line.find("Error:") != std::string::npos) {
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0F, 0.4F, 0.4F, 1.0F));
                    ImGui::TextUnformatted(line.c_str());
                    ImGui::PopStyleColor();
                } else if (line.find("Compilation Successful") != std::string::npos) {
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.4F, 1.0F, 0.4F, 1.0F));
                    ImGui::TextUnformatted(line.c_str());
                    ImGui::PopStyleColor();
                } else {
                    ImGui::TextUnformatted(line.c_str());
                }
                lineIndex++;
            }
        }
    }
    ImGui::EndChild();
}

void IDEPanel::Draw(Control::AppState& state,
                    Control::SessionController& session,
                    const std::function<void(const std::string&)>& onOpenMidiFile) {
    if (!state.ide.open) {
        return;
    }

    if (!Frontend::Platform::SupportsIDE()) {
        state.ide.open = false;
        return;
    }

    ImGui::SetNextWindowSize(ImVec2(800.0F * state.render.uiScale, 600.0F * state.render.uiScale),
                             ImGuiCond_FirstUseEver);
    if (ImGui::Begin("65C02 Code Editor (LLVM-MOS)", &state.ide.open)) {
        docStore_.InitTabs(state);

        DrawToolbar(state, session, onOpenMidiFile);
        ImGui::Separator();

        const float outputHeight = 150.0F * state.render.uiScale;
        const float availableHeight = ImGui::GetContentRegionAvail().y;
        const float editorSectionHeight = availableHeight - outputHeight - (30.0F * state.render.uiScale);

        const bool showSidebar = (state.ide.mode != Control::IDEMode::ASM);
        if (showSidebar) {
            DrawSDKLibrariesSidebar(state, editorSectionHeight);
            ImGui::SameLine();
            DrawTabsAndEditor(state, ImGui::GetContentRegionAvail().x, editorSectionHeight);
        } else {
            DrawTabsAndEditor(state, 0.0F, editorSectionHeight);
        }

        DrawBuildOutput(state);
    }
    ImGui::End();
}

}  // namespace GUI
