#include "Frontend/GUI/IDEWindow.h"

#include <imgui.h>
#include <algorithm>
#include <cfloat>
#include <format>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "Frontend/Compiler/CompilerFrontend.h"
#include "Frontend/Control/EmulationState.h"
#include "Frontend/Control/IDEBuildService.h"
#include "Frontend/Control/IDEState.h"
#include "Frontend/Control/RomCartridgeController.h"
#include "Frontend/Control/SDKManager.h"
#include "Frontend/Control/StorageScriptController.h"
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

void IDEPanel::ToggleOpen(Control::IDEState& ide) {
    ide.open = !ide.open;
    if (ide.open) {
        InvalidateLibraryCache();
        if (docStore_.Tabs().empty() && ide.code.empty()) {
            ide.code = "// Write your C or Assembly here!\n";
        }
    }
}

void IDEPanel::InvalidateLibraryCache() noexcept {
    cachedLibsMode_.reset();
    availableLibraries_.clear();
}

const std::vector<std::string>& IDEPanel::GetCachedLibraries(Control::IDEMode mode) {
    if (!cachedLibsMode_.has_value() || *cachedLibsMode_ != mode) {
        availableLibraries_ = Control::SDKManager::GetAvailableLibraries(mode);
        cachedLibsMode_ = mode;
    }
    return availableLibraries_;
}

void IDEPanel::RefreshOutputCache(const std::string& outputLog) {
    if (outputLog == cachedOutputLog_) {
        return;
    }
    cachedOutputLog_ = outputLog;
    cachedDiagnostics_.clear();
    cachedOutputLines_.clear();

    if (cachedOutputLog_.empty()) {
        return;
    }

    cachedDiagnostics_ = CompilerFrontend::ParseDiagnostics(cachedOutputLog_);

    std::istringstream stream(cachedOutputLog_);
    std::string line;
    int lineIndex = 0;

    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty()) {
            cachedOutputLines_.push_back(CachedOutputLine{});
            continue;
        }

        std::optional<size_t> matchedDiagIdx;
        for (size_t i = 0; i < cachedDiagnostics_.size(); ++i) {
            const auto& diag = cachedDiagnostics_[i];
            if (diag.line > 0 && !diag.message.empty() && line.find(diag.message) != std::string::npos) {
                matchedDiagIdx = i;
                break;
            }
        }

        CachedOutputLine entry;
        entry.text = std::move(line);
        if (matchedDiagIdx.has_value()) {
            const auto& diag = cachedDiagnostics_[*matchedDiagIdx];
            entry.kind = CachedOutputLine::Kind::Diagnostic;
            entry.diagnosticIndex = matchedDiagIdx;
            entry.selectableLabel = entry.text + "##diag_" + std::to_string(lineIndex);
            entry.tooltipText = std::format("Click to jump to {}:{}", diag.file, diag.line);
        } else if (entry.text.find(": error:") != std::string::npos ||
                   entry.text.find("Error:") != std::string::npos) {
            entry.kind = CachedOutputLine::Kind::Error;
        } else if (entry.text.find("Compilation Successful") != std::string::npos) {
            entry.kind = CachedOutputLine::Kind::Success;
        }
        cachedOutputLines_.push_back(std::move(entry));
        ++lineIndex;
    }
}

bool IDEPanel::PrepareAndSaveForCompile(Control::IDEState& ide) {
    ide.outputLog.clear();
    IDETab* activeTab = docStore_.ActiveEditableTab();
    if (activeTab == nullptr) {
        ide.outputLog = "Error: No active source file to compile.";
        return false;
    }

    ide.code = IDEDocumentStore::GetSanitizedTabCode(*activeTab);
    ide.currentFilePath = activeTab->filePath;
    if (ide.currentFilePath.empty()) {
        ide.outputLog = "Error: Please save your file before compiling.";
        return false;
    }

    return docStore_.SaveActiveDocument(ide, ide.currentFilePath);
}

void IDEPanel::ApplyBuildDiagnostics(const std::vector<Diagnostic>& diagnostics, bool jumpOnErrors) {
    docStore_.ApplyDiagnosticsToTabs(diagnostics);
    if (jumpOnErrors) {
        const auto errorIt = std::ranges::find_if(diagnostics, &Diagnostic::isError);
        if (errorIt != diagnostics.end()) {
            docStore_.JumpToDiagnostic(*errorIt);
        }
    }
}

void IDEPanel::RequestOpenFile(Control::IDEState& ide,
                               const std::function<void(const std::string&)>& onOpenMidiFile) {
    Frontend::Platform::OpenFile(
        Frontend::Platform::FileDialogRequest{
            .key = "IDE_OpenFile",
            .title = "Open Source File",
            .nativeFilters = ".c,.s,.asm,.mid,.midi,.*",
            .webAccept = ".c,.s,.asm,.mid,.midi",
            .defaultPath = ".",
        },
        [this, &ide, onOpenMidiFile](const Frontend::Platform::PickedFile& picked) {
            if (picked.pathOrName.ends_with(".mid") || picked.pathOrName.ends_with(".midi")) {
                if (onOpenMidiFile) {
                    onOpenMidiFile(picked.pathOrName);
                }
                ide.mode = Control::IDEMode::MIDI;
                return;
            }
            if (picked.isInMemory) {
                const std::string content(picked.bytes.begin(), picked.bytes.end());
                docStore_.OpenDocument(ide, picked.pathOrName, content);
                return;
            }
            std::ifstream fileIn(picked.pathOrName);
            if (fileIn) {
                std::ostringstream stringStream;
                stringStream << fileIn.rdbuf();
                docStore_.OpenDocument(ide, picked.pathOrName, stringStream.str());
            } else {
                ide.outputLog = "Failed to open " + picked.pathOrName;
            }
        });
}

void IDEPanel::RequestSaveFileAs(Control::IDEState& ide) {
    Frontend::Platform::SaveFile(
        Frontend::Platform::FileDialogRequest{
            .key = "IDE_SaveFile",
            .title = "Save File As",
            .nativeFilters = ".c,.s,.asm,.*",
            .defaultPath = ".",
            .showOverwriteConfirmation = true,
        },
        [this, &ide](const std::string& filePath) {
            docStore_.SaveActiveDocument(ide, filePath);
        });
}

void IDEPanel::DrawSDKLibrariesSidebar(Control::IDEState& ide, float uiScale, float height) {
    ImGui::BeginChild("##IDELibsSidebar", ImVec2(170.0F * uiScale, height), true);
    ImGui::TextUnformatted("SDK Libraries");
    ImGui::Separator();

    const std::vector<std::string>& libs = GetCachedLibraries(ide.mode);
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
                docStore_.InsertIncludeInActiveTab(ide, lib);
            }
            ImGui::EndPopup();
        }
    }

    ImGui::EndChild();
}

void IDEPanel::DrawTabsAndEditor(Backend::IEmulatorBackend* backend,
                                 Control::IDEState& ide,
                                 const Control::ROMState& rom,
                                 float width,
                                 float height) {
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
                if (tab.id != lastTooltipTabId_ || backend != lastTooltipBackend_ || &rom != lastTooltipRom_) {
                    tab.editor.SetTooltipCallback([backend, &rom](const std::string& word) {
                        return SourceHoverInspector::InspectWord(backend, rom.symbols, word);
                    });
                    lastTooltipTabId_ = tab.id;
                    lastTooltipBackend_ = backend;
                    lastTooltipRom_ = &rom;
                }
                tab.editor.Render("##CodeEditor", ImVec2(0.0F, height - 35.0F));

                const bool switchedTab = (tab.id != lastSyncedTabId_);
                if (!tab.isReadOnly && (switchedTab || tab.editor.IsTextChanged())) {
                    ide.currentFilePath = tab.filePath;
                    ide.code = IDEDocumentStore::GetSanitizedTabCode(tab);
                } else if (tab.isReadOnly && switchedTab) {
                    ide.currentFilePath.clear();
                }
                lastSyncedTabId_ = tab.id;

                ImGui::EndTabItem();
            }

            if (!open) {
                tabToClose = i;
            }
        }

        if (ImGui::TabItemButton("+", ImGuiTabItemFlags_Trailing | ImGuiTabItemFlags_NoTooltip)) {
            docStore_.CreateNewTab(ide);
        }

        ImGui::EndTabBar();

        if (tabToClose.has_value() && tabToClose.value() < tabs.size()) {
            docStore_.CloseTab(tabToClose.value(), ide);
        }
    }

    if (tabs.empty()) {
        ImGui::Spacing();
        ImGui::TextDisabled("No file open. Click '+' or 'Open File' to start editing.");
    }

    ImGui::EndChild();
}

void IDEPanel::DrawFileToolbar(Control::IDEState& ide,
                               const std::function<void(const std::string&)>& onOpenMidiFile) {
    if (ImGui::Button("Open File")) {
        RequestOpenFile(ide, onOpenMidiFile);
    }
    ShowHoveredTooltip("Open source code or MIDI file");

    ImGui::SameLine();
    const bool canSave = docStore_.CanSaveActiveTab();

    ImGui::BeginDisabled(!canSave);
    if (ImGui::Button("Save")) {
        if (ide.currentFilePath.empty()) {
            RequestSaveFileAs(ide);
        } else {
            docStore_.SaveActiveDocument(ide, ide.currentFilePath);
        }
    }
    ShowHoveredTooltip(canSave ? "Save current file to disk" : "Active file is read-only or no file is open",
                       ImGuiHoveredFlags_AllowWhenDisabled);

    ImGui::SameLine();
    if (ImGui::Button("Save As")) {
        RequestSaveFileAs(ide);
    }
    ShowHoveredTooltip(canSave ? "Save current file with a new filename" : "Active file is read-only or no file is open",
                       ImGuiHoveredFlags_AllowWhenDisabled);
    ImGui::EndDisabled();

    ImGui::SameLine();
    ImGui::TextUnformatted("|");
    ImGui::SameLine();

    if (docStore_.Tabs().empty()) {
        ImGui::TextUnformatted("File: (None)");
    } else if (!ide.currentFilePath.empty()) {
        const std::string label = "File: " + ide.currentFilePath;
        ImGui::TextUnformatted(label.c_str());
    } else {
        ImGui::TextUnformatted("File: (Unsaved)");
    }
}

void IDEPanel::DrawCompilerToolbar(Backend::IEmulatorBackend* backend,
                                   Control::IDEState& ide,
                                   Control::ROMState& rom,
                                   Control::EmulationState& emulation,
                                   Control::RomCartridgeController& romCartridge,
                                   Control::StorageScriptController& storage) {
    const bool isC = (ide.mode == Control::IDEMode::C);
    const bool isAsm = (ide.mode == Control::IDEMode::ASM);
    const bool isMicroDOS = (ide.mode == Control::IDEMode::MicroDOS);

    if (ImGui::RadioButton("C", isC)) {
        ide.mode = Control::IDEMode::C;
        docStore_.UpdateActiveTabLanguageDefinition(ide);
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("ASM", isAsm)) {
        ide.mode = Control::IDEMode::ASM;
        docStore_.UpdateActiveTabLanguageDefinition(ide);
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("MicroDOS (C)", isMicroDOS)) {
        ide.mode = Control::IDEMode::MicroDOS;
        docStore_.UpdateActiveTabLanguageDefinition(ide);
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("MIDI", ide.mode == Control::IDEMode::MIDI)) {
        ide.mode = Control::IDEMode::MIDI;
    }

    ImGui::SameLine();
    ImGui::Spacing();
    ImGui::SameLine();

    const bool canCompile = docStore_.CanCompileActiveTab();

    ImGui::BeginDisabled(!canCompile);
    if (ImGui::Button("Compile & Run")) {
        if (PrepareAndSaveForCompile(ide)) {
            const auto res = Control::IDEBuildService::CompileAndDeploy(
                ide, rom, emulation, backend, romCartridge, storage);
            if (res.has_value()) {
                ApplyBuildDiagnostics(res->diagnostics, false);
            } else {
                ApplyBuildDiagnostics(res.error().diagnostics, true);
            }
        }
    }
    ShowHoveredTooltip(canCompile ? "Compile source code and run on simulator" : "Active tab is read-only or empty",
                       ImGuiHoveredFlags_AllowWhenDisabled);

    ImGui::SameLine();
    if (ImGui::Button("Compile & Export")) {
        if (PrepareAndSaveForCompile(ide)) {
            const auto prep = Control::IDEBuildService::CompileForExport(ide);
            if (prep.has_value()) {
                ApplyBuildDiagnostics(prep->diagnostics, false);
                const bool isMicroDosApp = prep->isMicroDosApp;
                Frontend::Platform::SaveFile(
                    Frontend::Platform::FileDialogRequest{
                        .key = isMicroDosApp ? "IDE_ExportAppDlg" : "IDE_ExportBinDlg",
                        .title = isMicroDosApp ? "Export MicroDOS App As" : "Export Binary As",
                        .nativeFilters = isMicroDosApp ? ".app" : ".bin",
                        .defaultPath = ".",
                        .showOverwriteConfirmation = true,
                    },
                    [&ide, isMicroDosApp](const std::string& exportPath) {
                        const auto exportRes =
                            Control::IDEBuildService::ExportArtifact(ide, exportPath, isMicroDosApp);
                        if (exportRes.has_value()) {
                            ide.outputLog += "\n" + exportRes.value();
                        } else {
                            ide.outputLog += "\n" + exportRes.error();
                        }
                        ide.exportBinary.clear();
                    });
            } else {
                ApplyBuildDiagnostics(prep.error().diagnostics, true);
            }
        }
    }
    ShowHoveredTooltip(canCompile ? "Compile source code and export binary ROM" : "Active tab is read-only or empty",
                       ImGuiHoveredFlags_AllowWhenDisabled);
    ImGui::EndDisabled();
}

void IDEPanel::DrawToolbar(Backend::IEmulatorBackend* backend,
                           Control::IDEState& ide,
                           Control::ROMState& rom,
                           Control::EmulationState& emulation,
                           Control::RomCartridgeController& romCartridge,
                           Control::StorageScriptController& storage,
                           const std::function<void(const std::string&)>& onOpenMidiFile) {
    DrawFileToolbar(ide, onOpenMidiFile);
    ImGui::Separator();
    DrawCompilerToolbar(backend, ide, rom, emulation, romCartridge, storage);
}

void IDEPanel::DrawBuildOutput(Control::IDEState& ide) {
    RefreshOutputCache(ide.outputLog);

    ImGui::TextUnformatted("Build Output:");
    ImGui::SameLine();
    if (ImGui::SmallButton("Clear")) {
        ide.outputLog.clear();
        RefreshOutputCache(ide.outputLog);
        docStore_.ApplyDiagnosticsToTabs({});
    }

    if (ImGui::BeginChild("##BuildOutputChild", ImVec2(-FLT_MIN, -FLT_MIN), true,
                          ImGuiWindowFlags_HorizontalScrollbar)) {
        if (cachedOutputLines_.empty()) {
            ImGui::TextDisabled("No build output.");
        } else {
            for (const auto& entry : cachedOutputLines_) {
                if (entry.text.empty()) {
                    ImGui::Spacing();
                    continue;
                }

                if (entry.kind == CachedOutputLine::Kind::Diagnostic && entry.diagnosticIndex.has_value()) {
                    const auto& diag = cachedDiagnostics_[*entry.diagnosticIndex];
                    const ImVec4 color = diag.isError ? ImVec4(1.0F, 0.4F, 0.4F, 1.0F)
                                                      : ImVec4(1.0F, 0.85F, 0.3F, 1.0F);
                    ImGui::PushStyleColor(ImGuiCol_Text, color);
                    if (ImGui::Selectable(entry.selectableLabel.c_str(), false)) {
                        docStore_.JumpToDiagnostic(diag);
                    }
                    ImGui::PopStyleColor();
                    ShowHoveredTooltip(entry.tooltipText);
                } else if (entry.kind == CachedOutputLine::Kind::Error) {
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0F, 0.4F, 0.4F, 1.0F));
                    ImGui::TextUnformatted(entry.text.c_str(), entry.text.c_str() + entry.text.size());
                    ImGui::PopStyleColor();
                } else if (entry.kind == CachedOutputLine::Kind::Success) {
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.4F, 1.0F, 0.4F, 1.0F));
                    ImGui::TextUnformatted(entry.text.c_str(), entry.text.c_str() + entry.text.size());
                    ImGui::PopStyleColor();
                } else {
                    ImGui::TextUnformatted(entry.text.c_str(), entry.text.c_str() + entry.text.size());
                }
            }
        }
    }
    ImGui::EndChild();
}

void IDEPanel::Draw(Backend::IEmulatorBackend* backend,
                    Control::IDEState& ide,
                    Control::ROMState& rom,
                    Control::EmulationState& emulation,
                    float uiScale,
                    Control::RomCartridgeController& romCartridge,
                    Control::StorageScriptController& storage,
                    const std::function<void(const std::string&)>& onOpenMidiFile) {
    if (!ide.open) {
        return;
    }

    if (!Frontend::Platform::SupportsIDE()) {
        ide.open = false;
        return;
    }

    ImGui::SetNextWindowSize(ImVec2(800.0F * uiScale, 600.0F * uiScale), ImGuiCond_FirstUseEver);
    if (ImGui::Begin("65C02 Code Editor (LLVM-MOS)", &ide.open)) {
        docStore_.InitTabs(ide);

        DrawToolbar(backend, ide, rom, emulation, romCartridge, storage, onOpenMidiFile);
        ImGui::Separator();

        const float outputHeight = 150.0F * uiScale;
        const float availableHeight = ImGui::GetContentRegionAvail().y;
        const float editorSectionHeight = availableHeight - outputHeight - (30.0F * uiScale);

        const bool showSidebar = (ide.mode != Control::IDEMode::ASM);
        if (showSidebar) {
            DrawSDKLibrariesSidebar(ide, uiScale, editorSectionHeight);
            ImGui::SameLine();
            DrawTabsAndEditor(backend, ide, rom, ImGui::GetContentRegionAvail().x, editorSectionHeight);
        } else {
            DrawTabsAndEditor(backend, ide, rom, 0.0F, editorSectionHeight);
        }

        DrawBuildOutput(ide);
    }
    ImGui::End();
}

}  // namespace GUI
