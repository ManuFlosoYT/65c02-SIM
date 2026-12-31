#include "Frontend/GUI/Debugger/DisassemblerWindow.h"

#include <imgui.h>

#include <filesystem>
#include <format>
#include <string>
#include <string_view>

#include "Backend/IEmulatorBackend.h"
#include "Frontend/Control/EmulationState.h"
#include "Frontend/GUI/Debugger/DebuggerContext.h"
#include "Frontend/GUI/Debugger/SymbolPickerWidget.h"
#include "Hardware/CPU/Disassembler.h"

namespace GUI {

namespace {

[[nodiscard]] std::string FormatSymbolizedOperand(const Hardware::DisassembledInstruction& inst,
                                                  std::string_view symbolName,
                                                  std::string_view originalOperands) {
    switch (inst.mode) {
        case Hardware::AddressingMode::ZeroPage:
        case Hardware::AddressingMode::Absolute:
        case Hardware::AddressingMode::Relative:
            return std::string(symbolName);
        case Hardware::AddressingMode::ZeroPageX:
        case Hardware::AddressingMode::AbsoluteX:
            return std::format("{},X", symbolName);
        case Hardware::AddressingMode::ZeroPageY:
        case Hardware::AddressingMode::AbsoluteY:
            return std::format("{},Y", symbolName);
        case Hardware::AddressingMode::Indirect:
        case Hardware::AddressingMode::ZeroPageIndirect:
            return std::format("({})", symbolName);
        case Hardware::AddressingMode::IndirectX:
        case Hardware::AddressingMode::AbsoluteIndexedIndirect:
            return std::format("({},X)", symbolName);
        case Hardware::AddressingMode::IndirectY:
            return std::format("({}),Y", symbolName);
        case Hardware::AddressingMode::ZeroPageRelative: {
            const size_t comma = originalOperands.find(',');
            if (comma != std::string_view::npos) {
                return std::format("{}{}", originalOperands.substr(0, comma + 2), symbolName);
            }
            return std::string(originalOperands);
        }
        default:
            return std::string(originalOperands);
    }
}

void ResolveSymbolsForInstruction(const Control::SymbolTable& symbols,
                                  uint16_t currentAddr,
                                  const Hardware::DisassembledInstruction& inst,
                                  std::string& labelText,
                                  std::string& opText,
                                  std::string& sourceText) {
    if (!symbols.IsLoaded()) {
        return;
    }

    if (const auto* sym = symbols.GetSymbolAtAddress(currentAddr)) {
        labelText = sym->name;
    }

    if (const auto* line = symbols.GetLineForAddress(currentAddr)) {
        if (const auto* file = symbols.GetFile(line->fileId)) {
            sourceText = std::format("{}:{}", file->name, line->line);
        }
    }

    if (!inst.hasOperand || inst.mode == Hardware::AddressingMode::Immediate) {
        return;
    }
    if (const auto* opSym = symbols.GetSymbolAtAddress(inst.operandValue)) {
        opText = FormatSymbolizedOperand(inst, opSym->name, opText);
    }
}

}  // namespace

void DisassemblerPanel::Draw(DebuggerContext& ctx) {
    if (!ctx.backend) {
        return;
    }

    SymbolPickerWidget::DrawLoadButton("LoadDbgDlgKey", ctx.rom, ctx.backend);

    ImGui::SameLine();
    ImGui::Checkbox("Hybrid C/ASM", &showHybrid_);

    if (ctx.rom.symbols.IsLoaded()) {
        ImGui::SameLine();
        const std::string loadedText = std::format(
            "Loaded {} symbols and {} labels", ctx.rom.symbols.GetSymbolCount(), ctx.rom.symbols.GetLabelCount());
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::TextUnformatted(loadedText.c_str());
        ImGui::PopStyleColor();
    }

    ImGui::Spacing();

    ImGui::BeginChild("DisassemblyScroll", ImVec2(0, 0), ImGuiChildFlags_Borders);

    if (ImGui::BeginTable("DisassemblyTable", 6,
                          ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersOuter |
                              ImGuiTableFlags_BordersV)) {
        ImGui::TableSetupColumn("Label", ImGuiTableColumnFlags_WidthFixed, 120.0F * ctx.uiScale);
        ImGui::TableSetupColumn("Address", ImGuiTableColumnFlags_WidthFixed, 60.0F * ctx.uiScale);
        ImGui::TableSetupColumn("Bytes", ImGuiTableColumnFlags_WidthFixed, 80.0F * ctx.uiScale);
        ImGui::TableSetupColumn("Mnemonic", ImGuiTableColumnFlags_WidthFixed, 60.0F * ctx.uiScale);
        ImGui::TableSetupColumn("Operands", ImGuiTableColumnFlags_WidthFixed, 100.0F * ctx.uiScale);
        ImGui::TableSetupColumn("Source", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();

        const uint16_t progCounter = ctx.backend->GetCPU().PC;
        // Heuristic reverse scan to find instruction boundary
        uint16_t currentAddr = (progCounter > 32) ? progCounter - 32 : 0;

        int lastLineNumber = -1;
        unsigned int lastFileId = 0;

        for (int i = 0; i < 50; i++) {
            const Hardware::DisassembledInstruction instr =
                Hardware::Disassembler::Disassemble(ctx.backend->GetMem(), currentAddr);

            std::string labelText;
            std::string sourceText;
            std::string opText = instr.operands;

            ResolveSymbolsForInstruction(ctx.rom.symbols, currentAddr, instr, labelText, opText, sourceText);

            if (showHybrid_ && ctx.rom.symbols.IsLoaded()) {
                if (const auto* line = ctx.rom.symbols.GetLineForAddress(currentAddr)) {
                    if (line->line > 0 &&
                        (line->line != static_cast<unsigned int>(lastLineNumber) || line->fileId != lastFileId)) {
                        lastLineNumber = static_cast<int>(line->line);
                        lastFileId = line->fileId;

                        std::string srcCode = ctx.rom.symbols.GetSourceLine(line->fileId, line->line);
                        const size_t startPos = srcCode.find_first_not_of(" \t\r\n");
                        if (startPos != std::string::npos) {
                            srcCode = srcCode.substr(startPos);
                        }

                        const auto* file = ctx.rom.symbols.GetFile(line->fileId);
                        const std::string fname = file ? std::filesystem::path(file->name).filename().string() : "";

                        ImGui::TableNextRow();
                        ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0,
                                               ImGui::GetColorU32(ImVec4(0.12F, 0.22F, 0.16F, 0.85F)));
                        ImGui::TableSetColumnIndex(0);
                        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.4F, 0.85F, 0.5F, 1.0F));
                        if (!fname.empty()) {
                            ImGui::Text("// %s:%u", fname.c_str(), line->line);
                        } else {
                            ImGui::Text("// Line %u", line->line);
                        }
                        ImGui::TableSetColumnIndex(5);
                        ImGui::TextUnformatted(srcCode.c_str());
                        ImGui::PopStyleColor();
                    }
                }
            }

            ImGui::TableNextRow();
            if (currentAddr == progCounter) {
                ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, ImGui::GetColorU32(ImVec4(0.3F, 0.3F, 0.7F, 0.6F)));
            }

            ImGui::TableNextColumn();
            if (!labelText.empty()) {
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.6F, 0.8F, 1.0F, 1.0F));
                ImGui::TextUnformatted(labelText.c_str());
                ImGui::PopStyleColor();
            }

            ImGui::TableNextColumn();
            ImGui::TextUnformatted(instr.address.c_str());

            ImGui::TableNextColumn();
            ImGui::TextUnformatted(instr.bytes.c_str());

            ImGui::TableNextColumn();
            ImGui::TextUnformatted(instr.mnemonic.c_str());

            ImGui::TableNextColumn();
            ImGui::TextUnformatted(opText.c_str());

            ImGui::TableNextColumn();
            if (!sourceText.empty()) {
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.5F, 0.5F, 0.5F, 1.0F));
                ImGui::TextUnformatted(sourceText.c_str());
                ImGui::PopStyleColor();
            }

            const uint16_t prevAddr = currentAddr;
            currentAddr += instr.size;
            if (currentAddr < instr.size) {
                break;
            }
            if (prevAddr < progCounter && currentAddr > progCounter) {
                currentAddr = progCounter;
            }
        }
        ImGui::EndTable();
    }

    ImGui::EndChild();
}

}  // namespace GUI
