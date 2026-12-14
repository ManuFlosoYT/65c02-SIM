#include "Frontend/GUI/Debugger/DebuggerWindow.h"

#include <imgui.h>

#include <algorithm>
#include <array>

#include "Backend/IEmulatorBackend.h"
#include "Frontend/Control/AppState.h"
#include "Frontend/GUI/Debugger/DebugExecutionController.h"
#include "Frontend/GUI/Debugger/DebuggerContext.h"

namespace GUI {

namespace {

void DrawMemoryRow(Backend::IEmulatorBackend& backend,
                   Hardware::Bus& bus,
                   int row,
                   uint16_t pc,
                   bool heatmapEnabled,
                   float scale) {
    ImGui::TableNextRow();
    ImGui::TableNextColumn();

    ImGui::TextDisabled("%04X", row * 16);

    const ImVec4 baseFrameBg = ImGui::GetStyleColorVec4(ImGuiCol_FrameBg);

    for (int col = 0; col < 16; col++) {
        ImGui::TableNextColumn();
        const Hardware::Word addr = static_cast<Hardware::Word>((row * 16) + col);
        Hardware::Byte val = bus.ReadDirect(addr);

        int colorsPushed = 0;
        if (heatmapEnabled) {
            if (addr == pc) {
                const ImVec4 pcCol(0.12F, 0.70F, 0.18F, 0.85F);
                ImGui::PushStyleColor(ImGuiCol_FrameBg, pcCol);
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0F, 1.0F, 1.0F, 1.0F));
                ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, ImGui::GetColorU32(pcCol));
                colorsPushed = 2;
            } else {
                const uint8_t w = bus.GetWriteHeat(addr);
                const uint8_t r = bus.GetReadHeat(addr);
                if (w > 0 || r > 0) {
                    const float rw = static_cast<float>(w) / 255.0F;
                    const float rb = static_cast<float>(r) / 255.0F;
                    const float t = std::max(rw, rb);
                    const float red = baseFrameBg.x * (1.0F - rw) + 0.90F * rw;
                    const float green = baseFrameBg.y * (1.0F - t) + 0.10F * t;
                    const float blue = baseFrameBg.z * (1.0F - rb) + 0.95F * rb;
                    const float alpha = baseFrameBg.w * (1.0F - t) + 0.90F * t;
                    const ImVec4 heatCol(red, green, blue, alpha);
                    ImGui::PushStyleColor(ImGuiCol_FrameBg, heatCol);
                    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0F, 1.0F, 1.0F, 1.0F));
                    ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, ImGui::GetColorU32(heatCol));
                    colorsPushed = 2;
                }
            }
        }

        ImGui::PushID(addr);
        ImGui::PushItemWidth(24.2F * scale);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(2.0F, ImGui::GetStyle().FramePadding.y));
        if (ImGui::InputScalar("##m", ImGuiDataType_U8, &val, nullptr, nullptr, "%02X",
                               ImGuiInputTextFlags_CharsHexadecimal)) {
            DebugExecutionController::WriteMemory(backend, addr, val);
        }
        ImGui::PopStyleVar();
        ImGui::PopItemWidth();
        ImGui::PopID();

        if (colorsPushed > 0) {
            ImGui::PopStyleColor(colorsPushed);
        }
    }
}

}  // namespace

void DebuggerPanel::DrawCPURegisters(DebuggerContext& ctx) {
    Backend::IEmulatorBackend& backend = *ctx.state.backend;
    const Hardware::CPU& cpu = backend.GetCPU();
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.7F, 0.7F, 1.0F, 1.0F));
    ImGui::TextUnformatted("CPU Registers");
    ImGui::PopStyleColor();

    ImGui::PushItemWidth(100.0F * ctx.uiScale);

    uint16_t pcVal = cpu.PC;
    if (ImGui::InputScalar("PC", ImGuiDataType_U16, &pcVal, nullptr, nullptr, "%04X",
                           ImGuiInputTextFlags_CharsHexadecimal)) {
        DebugExecutionController::SetRegister(backend, CpuRegister::PC, pcVal);
    }

    uint16_t spVal = cpu.SP;
    if (ImGui::InputScalar("SP", ImGuiDataType_U16, &spVal, nullptr, nullptr, "%04X",
                           ImGuiInputTextFlags_CharsHexadecimal)) {
        DebugExecutionController::SetRegister(backend, CpuRegister::SP, spVal);
    }

    uint8_t aVal = cpu.A;
    if (ImGui::InputScalar("A", ImGuiDataType_U8, &aVal, nullptr, nullptr, "%02X",
                           ImGuiInputTextFlags_CharsHexadecimal)) {
        DebugExecutionController::SetRegister(backend, CpuRegister::A, aVal);
    }

    uint8_t xVal = cpu.X;
    if (ImGui::InputScalar("X", ImGuiDataType_U8, &xVal, nullptr, nullptr, "%02X",
                           ImGuiInputTextFlags_CharsHexadecimal)) {
        DebugExecutionController::SetRegister(backend, CpuRegister::X, xVal);
    }

    uint8_t yVal = cpu.Y;
    if (ImGui::InputScalar("Y", ImGuiDataType_U8, &yVal, nullptr, nullptr, "%02X",
                           ImGuiInputTextFlags_CharsHexadecimal)) {
        DebugExecutionController::SetRegister(backend, CpuRegister::Y, yVal);
    }

    ImGui::PopItemWidth();
}

void DebuggerPanel::DrawMemoryEditor(DebuggerContext& ctx) {
    Control::AppState& state = ctx.state;
    Hardware::Bus& bus = state.backend->GetMem();
    if (!state.backend->IsPaused() && state.debugger.heatmapEnabled) {
        const float dt = ImGui::GetIO().DeltaTime;
        const auto decay = static_cast<uint8_t>(std::clamp(static_cast<int>(255.0F * dt / 0.8F), 1, 255));
        bus.DecayHeatmap(decay);
    }

    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.7F, 0.7F, 1.0F, 1.0F));
    ImGui::TextUnformatted("Memory Editor (0x0000-0xFFFF)");
    ImGui::PopStyleColor();
    ImGui::SameLine();
    ImGui::Checkbox("Heatmap", &state.debugger.heatmapEnabled);
    heatmapEnabled_ = state.debugger.heatmapEnabled;
    if (heatmapEnabled_) {
        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.2F, 0.9F, 0.3F, 1.0F), "PC");
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.9F, 0.3F, 0.3F, 1.0F), "Write");
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.3F, 0.6F, 1.0F, 1.0F), "Read");
    }

    if (ImGui::BeginChild("MemEditScroll", ImVec2(0, -ImGui::GetFrameHeightWithSpacing() * 4.0F),
                          ImGuiChildFlags_Borders)) {
        if (ImGui::BeginTable("MemTable", 17,
                              ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_ScrollY)) {
            ImGui::TableSetupColumn("Addr", ImGuiTableColumnFlags_WidthFixed, 45.0F * ctx.uiScale);
            static constexpr std::array<const char*, 16> kHexHeaders = {
                "0", "1", "2", "3", "4", "5", "6", "7",
                "8", "9", "A", "B", "C", "D", "E", "F"
            };
            for (const char* header : kHexHeaders) {
                ImGui::TableSetupColumn(header, ImGuiTableColumnFlags_WidthFixed, 24.2F * ctx.uiScale);
            }
            ImGui::TableHeadersRow();

            const uint16_t pc = state.backend->GetCPU().PC;
            ImGuiListClipper clipper;
            clipper.Begin((0xFFFF + 1) / 16);
            while (clipper.Step()) {
                for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; row++) {
                    DrawMemoryRow(*state.backend, bus, row, pc, heatmapEnabled_, ctx.uiScale);
                }
            }
            ImGui::EndTable();
        }
    }
    ImGui::EndChild();
}

void DebuggerPanel::DrawTools(DebuggerContext& ctx) {
    Backend::IEmulatorBackend& backend = *ctx.state.backend;
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.7F, 0.7F, 1.0F, 1.0F));
    ImGui::TextUnformatted("Tools");
    ImGui::PopStyleColor();

    ImGui::PushItemWidth(100.0F * ctx.uiScale);
    ImGui::InputScalar("Start", ImGuiDataType_U16, &startAddr_, nullptr, nullptr, "%04X",
                       ImGuiInputTextFlags_CharsHexadecimal);
    ImGui::SameLine();
    ImGui::InputScalar("End", ImGuiDataType_U16, &endAddr_, nullptr, nullptr, "%04X",
                       ImGuiInputTextFlags_CharsHexadecimal);
    ImGui::PopItemWidth();
    ImGui::SameLine();
    if (ImGui::Button("Fill Random Junk")) {
        DebugExecutionController::FuzzMemory(backend, startAddr_, endAddr_);
    }

    if (ImGui::Button("Corrupt Random Byte")) {
        DebugExecutionController::CorruptRandomByte(backend);
    }
}

void DebuggerPanel::Draw(DebuggerContext& ctx) {
    if (!ctx.state.backend) {
        return;
    }
    DrawCPURegisters(ctx);

    ImGui::Separator();
    ImGui::Spacing();

    DrawMemoryEditor(ctx);

    ImGui::Separator();
    ImGui::Spacing();

    DrawTools(ctx);
}

}  // namespace GUI
