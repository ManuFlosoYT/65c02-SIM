#include "Frontend/GUI/Debugger/MemoryScannerWindow.h"

#include <imgui.h>

#include <cstdint>
#include <format>
#include <string>

#include "Backend/IEmulatorBackend.h"
#include "Frontend/GUI/Debugger/DebuggerContext.h"
#include "Frontend/GUI/Debugger/MemoryDataFormatter.h"

namespace GUI {

namespace {

[[nodiscard]] std::uint16_t ReadScanValue(const Hardware::Bus& bus,
                                          std::uint16_t addr,
                                          Control::ScanType type) noexcept {
    if (type == Control::ScanType::U16) {
        return MemoryDataFormatter::ReadWordLE(bus, addr);
    }
    return bus.ReadDirect(addr);
}

void DrawResults(Hardware::Bus& bus, const Control::ScannerState& scan) {
    const bool isString = scan.query.type == Control::ScanType::String;
    const int digits = scan.query.type == Control::ScanType::U16 ? 4 : 2;
    if (!ImGui::BeginTable("ScanResults", 3,
                           ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders)) {
        return;
    }
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Address", ImGuiTableColumnFlags_WidthFixed, 90.0F);
    ImGui::TableSetupColumn("Previous", ImGuiTableColumnFlags_WidthFixed, 110.0F);
    ImGui::TableSetupColumn("Current");
    ImGui::TableHeadersRow();

    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(scan.candidates.size()));
    while (clipper.Step()) {
        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
            const auto& cand = scan.candidates.at(static_cast<std::size_t>(row));
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextUnformatted(std::format("0x{:04X}", cand.address).c_str());
            ImGui::TableSetColumnIndex(1);
            if (!isString) {
                ImGui::TextUnformatted(std::format("{:0{}X}", cand.previous, digits).c_str());
            }
            ImGui::TableSetColumnIndex(2);
            if (isString) {
                ImGui::TextUnformatted(Control::ReadText(bus, cand.address, scan.query.text.size()).c_str());
                continue;
            }
            const std::uint16_t current = ReadScanValue(bus, cand.address, scan.query.type);
            const bool changed = current != cand.previous;
            if (changed) {
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0F, 0.8F, 0.2F, 1.0F));
            }
            ImGui::TextUnformatted(std::format("{:0{}X}", current, digits).c_str());
            if (changed) {
                ImGui::PopStyleColor();
            }
        }
    }
    ImGui::EndTable();
}

}  // namespace

void MemoryScannerPanel::OnBackendChanged(Backend::IEmulatorBackend* /*backend*/) {
    Control::ClearScan(scanner_);
}

void MemoryScannerPanel::Reset() {
    scanner_ = Control::ScannerState{};
}

void MemoryScannerPanel::Draw(DebuggerContext& ctx) {
    if (!ctx.backend) {
        return;
    }
    Hardware::Bus& bus = ctx.backend->GetMem();
    auto read = [&bus](std::uint16_t addr) { return bus.ReadDirect(addr); };

    ImGui::TextUnformatted("Memory Scanner");
    ImGui::Separator();

    int type = static_cast<int>(scanner_.query.type);
    ImGui::SetNextItemWidth(120.0F * ctx.uiScale);
    if (ImGui::Combo("Type", &type, "8-bit\0" "16-bit LE\0" "String\0")) {
        scanner_.query.type = static_cast<Control::ScanType>(type);
        Control::ClearScan(scanner_);
        if (scanner_.query.type == Control::ScanType::U8) {
            scanner_.query.value &= 0xFFU;
        } else if (scanner_.query.type == Control::ScanType::String) {
            scanner_.query.filter = Control::ScanFilter::Exact;
        }
    }

    ImGui::SetNextItemWidth(90.0F * ctx.uiScale);
    ImGui::InputScalar("Start", ImGuiDataType_U16, &scanner_.startAddr, nullptr, nullptr, "0x%04X",
                       ImGuiInputTextFlags_CharsHexadecimal);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(90.0F * ctx.uiScale);
    ImGui::InputScalar("End", ImGuiDataType_U16, &scanner_.endAddr, nullptr, nullptr, "0x%04X",
                       ImGuiInputTextFlags_CharsHexadecimal);

    const bool isString = scanner_.query.type == Control::ScanType::String;
    if (isString) {
        ImGui::SetNextItemWidth(240.0F * ctx.uiScale);
        if (ImGui::InputText("Text", scanner_.text, sizeof(scanner_.text))) {
            scanner_.query.text = scanner_.text;
        }
    } else {
        ImGui::SetNextItemWidth(90.0F * ctx.uiScale);
        if (scanner_.query.type == Control::ScanType::U8) {
            auto val8 = static_cast<std::uint8_t>(scanner_.query.value & 0xFFU);
            if (ImGui::InputScalar("Value", ImGuiDataType_U8, &val8, nullptr, nullptr, "%02X",
                                   ImGuiInputTextFlags_CharsHexadecimal)) {
                scanner_.query.value = val8;
            }
        } else {
            ImGui::InputScalar("Value", ImGuiDataType_U16, &scanner_.query.value, nullptr, nullptr, "%04X",
                               ImGuiInputTextFlags_CharsHexadecimal);
        }
        ImGui::SameLine();
        ImGui::Checkbox("Unknown initial value", &scanner_.unknown);
    }

    ImGui::Spacing();
    if (ImGui::Button("First Scan")) {
        scanner_.candidates = Control::FirstScan(
            scanner_.query, scanner_.startAddr, scanner_.endAddr, scanner_.unknown && !isString, read);
        scanner_.scanned = true;
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(!scanner_.scanned);
    if (ImGui::Button("Next Scan")) {
        Control::NextScan(scanner_.candidates, scanner_.query, read);
    }
    ImGui::SameLine();
    if (!isString) {
        int filter = static_cast<int>(scanner_.query.filter);
        ImGui::SetNextItemWidth(150.0F * ctx.uiScale);
        if (ImGui::Combo("##Filter", &filter, "Exact value\0" "Increased\0" "Decreased\0" "Unchanged\0")) {
            scanner_.query.filter = static_cast<Control::ScanFilter>(filter);
        }
        ImGui::SameLine();
    }
    if (ImGui::Button("Reset")) {
        Control::ClearScan(scanner_);
    }
    ImGui::EndDisabled();

    ImGui::Text("%zu results", scanner_.candidates.size());
    DrawResults(bus, scanner_);
}

}  // namespace GUI
