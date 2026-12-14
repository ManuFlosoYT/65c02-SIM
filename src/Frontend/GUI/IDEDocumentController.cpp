#include "Frontend/GUI/IDEDocumentController.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_map>

#include "Frontend/Control/IDEState.h"
#include "Frontend/Control/SDKManager.h"
#include "Frontend/GUI/IDEUtils.h"

namespace GUI {

IDETab* IDEDocumentStore::ActiveEditableTab() noexcept {
    if (activeTabIndex_ >= tabs_.size() || tabs_.at(activeTabIndex_).isReadOnly) {
        return nullptr;
    }
    return &tabs_.at(activeTabIndex_);
}

const IDETab* IDEDocumentStore::ActiveEditableTab() const noexcept {
    if (activeTabIndex_ >= tabs_.size() || tabs_.at(activeTabIndex_).isReadOnly) {
        return nullptr;
    }
    return &tabs_.at(activeTabIndex_);
}

bool IDEDocumentStore::CanSaveActiveTab() const noexcept {
    return ActiveEditableTab() != nullptr;
}

bool IDEDocumentStore::CanCompileActiveTab() const noexcept {
    return ActiveEditableTab() != nullptr;
}

TextEditor::LanguageDefinition IDEDocumentStore::GetMOSLanguageDefinition() {
    TextEditor::LanguageDefinition langDef = TextEditor::LanguageDefinition::CPlusPlus();
    langDef.mName = "6502 Assembly";

    static constexpr std::array<const char*, 98> opcodes = {{
        "adc", "and", "asl", "bcc", "bcs", "beq", "bit", "bmi", "bne", "bpl", "brk", "bvc", "bvs", "clc",
        "cld", "cli", "clv", "cmp", "cpx", "cpy", "dec", "dex", "dey", "eor", "inc", "inx", "iny", "jmp",
        "jsr", "lda", "ldx", "ldy", "lsr", "nop", "ora", "pha", "php", "pla", "plp", "rol", "ror", "rti",
        "rts", "sbc", "sec", "sed", "sei", "sta", "stx", "sty", "tax", "tay", "tsx", "txa", "txs", "tya",
        "bra", "phx", "phy", "plx", "ply", "stz", "trb", "tsb", "wai", "stp",
        "bbr0", "bbr1", "bbr2", "bbr3", "bbr4", "bbr5", "bbr6", "bbr7",
        "bbs0", "bbs1", "bbs2", "bbs3", "bbs4", "bbs5", "bbs6", "bbs7",
        "rmb0", "rmb1", "rmb2", "rmb3", "rmb4", "rmb5", "rmb6", "rmb7",
        "smb0", "smb1", "smb2", "smb3", "smb4", "smb5", "smb6", "smb7"
    }};

    static constexpr std::array<const char*, 29> directives = {{
        ".byte", ".word", ".dword", ".short", ".fill", ".space", ".text", ".data", ".bss", ".rodata",
        ".section", ".globl", ".global", ".set", ".equ", ".ascii", ".asciz", ".org", ".include", ".incbin",
        ".macro", ".endm", ".endmacro", ".res", ".segment", ".export", ".import", ".align", ".addr"
    }};

    for (const auto* keyword : opcodes) {
        langDef.mKeywords.insert(keyword);
    }
    for (const auto* keyword : directives) {
        langDef.mKeywords.insert(keyword);
    }

    langDef.mSingleLineComment = ";";
    langDef.mCommentStart = "/*";
    langDef.mCommentEnd = "*/";

    langDef.mCaseSensitive = false;
    langDef.mAutoIndentation = true;

    return langDef;
}

void IDEDocumentStore::SetEditorText(TextEditor& editor, const std::string& text) {
    std::string sanitized = text;
    GUI::StripTrailingNewline(sanitized);
    editor.SetText(sanitized);
}

void IDEDocumentStore::InitTabs(Control::IDEState& ide) {
    if (initialized_) {
        return;
    }
    initialized_ = true;

    if (tabs_.empty()) {
        IDETab defaultTab;
        defaultTab.id = nextTabId_++;
        if (!ide.currentFilePath.empty()) {
            defaultTab.filePath = ide.currentFilePath;
            defaultTab.title = std::filesystem::path(ide.currentFilePath).filename().string();
        } else {
            defaultTab.title = "Untitled";
        }
        defaultTab.editor.SetPalette(TextEditor::GetDarkPalette());
        if (ide.mode == Control::IDEMode::ASM) {
            defaultTab.editor.SetLanguageDefinition(GetMOSLanguageDefinition());
        } else {
            defaultTab.editor.SetLanguageDefinition(TextEditor::LanguageDefinition::CPlusPlus());
        }
        if (!ide.code.empty()) {
            SetEditorText(defaultTab.editor, ide.code);
        }
        tabs_.push_back(std::move(defaultTab));
        activeTabIndex_ = 0;
    }
}

void IDEDocumentStore::UpdateActiveTabLanguageDefinition(const Control::IDEState& ide) {
    if (IDETab* tab = ActiveEditableTab(); tab != nullptr) {
        if (ide.mode == Control::IDEMode::ASM) {
            tab->editor.SetLanguageDefinition(GetMOSLanguageDefinition());
        } else {
            tab->editor.SetLanguageDefinition(TextEditor::LanguageDefinition::CPlusPlus());
        }
    }
}

void IDEDocumentStore::OpenLibInTab(const std::string& lib) {
    for (auto& tab : tabs_) {
        if (tab.title == lib) {
            tab.requestSelect = true;
            return;
        }
    }

    const std::string path = Control::SDKManager::ResolveLibPath(lib);
    std::string content;
    if (!path.empty()) {
        std::ifstream fileIn(path);
        if (fileIn) {
            std::ostringstream stringStream;
            stringStream << fileIn.rdbuf();
            content = stringStream.str();
        }
    }

    IDETab tab;
    tab.id = nextTabId_++;
    tab.title = lib;
    tab.filePath = path;
    tab.isReadOnly = true;
    tab.requestSelect = true;
    tab.editor.SetPalette(TextEditor::GetDarkPalette());
    tab.editor.SetLanguageDefinition(TextEditor::LanguageDefinition::CPlusPlus());
    tab.editor.SetReadOnly(true);
    SetEditorText(tab.editor, content);
    tabs_.push_back(std::move(tab));
}

void IDEDocumentStore::InsertIncludeInActiveTab(Control::IDEState& ide, const std::string& lib) {
    IDETab* targetTab = ActiveEditableTab();
    if (targetTab == nullptr) {
        for (auto& tab : tabs_) {
            if (!tab.isReadOnly) {
                targetTab = &tab;
                break;
            }
        }
    }

    if (targetTab == nullptr) {
        return;
    }

    const std::string currentText = targetTab->editor.GetText();
    const std::string includeHeaderQuote = "#include \"" + lib + "\"";
    const std::string includeHeaderAngle = "#include <" + lib + ">";

    if (currentText.find(includeHeaderQuote) != std::string::npos ||
        currentText.find(includeHeaderAngle) != std::string::npos) {
        return;
    }

    const std::string includeLine = "#include \"" + lib + "\"\n";
    const auto curPos = targetTab->editor.GetCursorPosition();
    targetTab->editor.SetCursorPosition(TextEditor::Coordinates(0, 0));
    targetTab->editor.InsertText(includeLine);
    targetTab->editor.SetCursorPosition(TextEditor::Coordinates(curPos.mLine + 1, curPos.mColumn));
    ide.code = GetSanitizedTabCode(*targetTab);
}

std::string IDEDocumentStore::GetSanitizedTabCode(const IDETab& tab) {
    std::string code = tab.editor.GetText();
    StripSpacesFromTrailingBlankLines(code);
    return code;
}

void IDEDocumentStore::OpenDocument(Control::IDEState& ide,
                                    const std::string& filePath,
                                    const std::string& content) {
    auto isEditorEmpty = [](const TextEditor& editor) {
        std::string text = editor.GetText();
        GUI::StripTrailingNewline(text);
        return text.empty();
    };

    if (IDETab* active = ActiveEditableTab();
        active != nullptr && active->filePath.empty() && isEditorEmpty(active->editor)) {
        active->filePath = filePath;
        active->title = std::filesystem::path(filePath).filename().string();
        SetEditorText(active->editor, content);
    } else {
        IDETab newTab;
        newTab.id = nextTabId_++;
        newTab.filePath = filePath;
        newTab.title = std::filesystem::path(filePath).filename().string();
        newTab.editor.SetPalette(TextEditor::GetDarkPalette());
        SetEditorText(newTab.editor, content);
        newTab.requestSelect = true;
        tabs_.push_back(std::move(newTab));
        activeTabIndex_ = tabs_.size() - 1;
    }

    ide.currentFilePath = filePath;
    ide.code = content;
    ide.outputLog = "Opened " + filePath;

    if (filePath.ends_with(".c")) {
        ide.mode = Control::IDEMode::C;
        tabs_.at(activeTabIndex_).editor.SetLanguageDefinition(TextEditor::LanguageDefinition::CPlusPlus());
    } else if (filePath.ends_with(".s") || filePath.ends_with(".asm")) {
        ide.mode = Control::IDEMode::ASM;
        tabs_.at(activeTabIndex_).editor.SetLanguageDefinition(GetMOSLanguageDefinition());
    }
}

bool IDEDocumentStore::SaveActiveDocument(Control::IDEState& ide, const std::string& filePath) {
    if (IDETab* tab = ActiveEditableTab(); tab != nullptr) {
        tab->filePath = filePath;
        tab->title = std::filesystem::path(filePath).filename().string();
        ide.code = GetSanitizedTabCode(*tab);
    }
    ide.currentFilePath = filePath;
    std::ofstream fileOut(ide.currentFilePath);
    if (fileOut) {
        fileOut << ide.code;
        ide.outputLog = "Saved " + ide.currentFilePath;
        return true;
    }
    ide.outputLog = "Failed to save " + ide.currentFilePath;
    return false;
}

void IDEDocumentStore::CreateNewTab(Control::IDEState& ide) {
    IDETab newTab;
    newTab.id = nextTabId_++;
    newTab.title = "Untitled";
    newTab.editor.SetPalette(TextEditor::GetDarkPalette());
    if (ide.mode == Control::IDEMode::ASM) {
        newTab.editor.SetLanguageDefinition(GetMOSLanguageDefinition());
    } else {
        newTab.editor.SetLanguageDefinition(TextEditor::LanguageDefinition::CPlusPlus());
    }
    newTab.requestSelect = true;
    tabs_.push_back(std::move(newTab));
    activeTabIndex_ = tabs_.size() - 1;
    ide.currentFilePath.clear();
    ide.code.clear();
}

void IDEDocumentStore::CloseTab(size_t index, Control::IDEState& ide) {
    if (index >= tabs_.size()) {
        return;
    }
    tabs_.erase(tabs_.begin() + static_cast<std::ptrdiff_t>(index));
    if (activeTabIndex_ >= tabs_.size()) {
        activeTabIndex_ = tabs_.empty() ? 0 : tabs_.size() - 1;
    }
    if (tabs_.empty()) {
        ide.code.clear();
        ide.currentFilePath.clear();
    } else if (!tabs_.at(activeTabIndex_).isReadOnly) {
        ide.code = GetSanitizedTabCode(tabs_.at(activeTabIndex_));
        ide.currentFilePath = tabs_.at(activeTabIndex_).filePath;
    } else {
        ide.currentFilePath.clear();
    }
}

std::optional<size_t> IDEDocumentStore::FindTabForDiagnostic(const Diagnostic& diag) const {
    const std::string diagFilename = std::filesystem::path(diag.file).filename().string();

    for (size_t i = 0; i < tabs_.size(); ++i) {
        const auto& tab = tabs_.at(i);
        if (!tab.filePath.empty()) {
            if (tab.filePath == diag.file ||
                std::filesystem::path(tab.filePath).filename().string() == diagFilename) {
                return i;
            }
        }
        if (tab.title == diagFilename) {
            return i;
        }
        if (!tab.isReadOnly && i == activeTabIndex_) {
            if (diagFilename.find(".c") != std::string::npos || diagFilename.find(".s") != std::string::npos) {
                return i;
            }
        }
    }
    return std::nullopt;
}

void IDEDocumentStore::ApplyDiagnosticsToTabs(const std::vector<Diagnostic>& diags) {
    for (auto& tab : tabs_) {
        tab.editor.SetErrorMarkers({});
    }

    std::unordered_map<size_t, TextEditor::ErrorMarkers> tabMarkers;
    for (const auto& diag : diags) {
        if (diag.line <= 0) {
            continue;
        }
        const auto tabIdx = FindTabForDiagnostic(diag);
        if (tabIdx.has_value() && tabIdx.value() < tabs_.size()) {
            auto& markers = tabMarkers[tabIdx.value()];
            auto it = markers.find(diag.line);
            if (it != markers.end()) {
                it->second += "\n" + diag.message;
            } else {
                markers[diag.line] = diag.message;
            }
        }
    }

    for (const auto& [idx, markers] : tabMarkers) {
        tabs_.at(idx).editor.SetErrorMarkers(markers);
    }
}

void IDEDocumentStore::JumpToDiagnostic(const Diagnostic& diag) {
    if (diag.line <= 0) {
        return;
    }

    const auto tabIdx = FindTabForDiagnostic(diag);
    if (tabIdx.has_value() && tabIdx.value() < tabs_.size()) {
        activeTabIndex_ = tabIdx.value();
        auto& tab = tabs_.at(activeTabIndex_);
        tab.requestSelect = true;
        const int line = std::max(0, diag.line - 1);
        const int col = std::max(0, diag.column - 1);
        tab.editor.SetCursorPosition(TextEditor::Coordinates(line, col));
        return;
    }

    const std::string diagFilename = std::filesystem::path(diag.file).filename().string();
    if (diagFilename.ends_with(".h")) {
        OpenLibInTab(diagFilename);
        if (!tabs_.empty()) {
            activeTabIndex_ = tabs_.size() - 1;
            auto& tab = tabs_.back();
            const int line = std::max(0, diag.line - 1);
            const int col = std::max(0, diag.column - 1);
            tab.editor.SetCursorPosition(TextEditor::Coordinates(line, col));
        }
    }
}

}  // namespace GUI
