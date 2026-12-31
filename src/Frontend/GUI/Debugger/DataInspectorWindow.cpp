#include "Frontend/GUI/Debugger/DataInspectorWindow.h"

#include <imgui.h>

#include <algorithm>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Backend/IEmulatorBackend.h"
#include "Frontend/GUI/Debugger/DebuggerContext.h"
#include "Frontend/GUI/ImGuiHelpers.h"
#include "Frontend/GUI/Style/Style.h"
#include "Frontend/Platform/PlatformInput.h"
#include "Hardware/Core/HardwareConstants.h"

namespace GUI {

namespace {

void RenderText(std::string_view text) {
    ImGui::TextUnformatted(text.data(), text.data() + text.size());
}

void RenderTextDisabled(std::string_view text) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextUnformatted(text.data(), text.data() + text.size());
    ImGui::PopStyleColor();
}

}  // namespace

void DataInspectorPanel::OnBackendChanged(Backend::IEmulatorBackend* /*backend*/) {
    selectedDeviceIdx_ = -1;
    cachedBackend_ = nullptr;
    cachedCycles_ = UINT64_MAX;
    lastStringsUpdateTime_ = -1.0;
    cachedStrings_.clear();
    cachedArrayBackend_ = nullptr;
    cachedArrayCycles_ = UINT64_MAX;
    cachedArraySnippet_.clear();
}

void DataInspectorPanel::DrawRangeControls(std::span<const Hardware::DeviceRegistration> devices, float scale) {
    RenderTextDisabled("Presets:");
    ImGui::SameLine();
    if (ImGui::SmallButton("Zero Page")) {
        startAddr_ = 0x0000U;
        endAddr_ = static_cast<uint16_t>(Hardware::kPageSize - 1U);
        selectedDeviceIdx_ = -1;
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Stack")) {
        startAddr_ = Hardware::kStackBase;
        endAddr_ = static_cast<uint16_t>(Hardware::kStackBase + Hardware::kPageSize - 1U);
        selectedDeviceIdx_ = -1;
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Vectors")) {
        startAddr_ = Hardware::kVectorNMI;
        endAddr_ = static_cast<uint16_t>(Hardware::kBusSize - 1U);
        selectedDeviceIdx_ = -1;
    }

    std::vector<const Hardware::DeviceRegistration*> validDevices;
    validDevices.reserve(devices.size());
    ForEachActiveBusDevice(devices, [&validDevices](const Hardware::DeviceRegistration& reg) {
        validDevices.push_back(&reg);
    });

    if (!validDevices.empty()) {
        ImGui::SameLine();
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 10.0F);
        const std::string previewText =
            (selectedDeviceIdx_ >= 0 && std::cmp_less(selectedDeviceIdx_, validDevices.size()))
                ? std::string(validDevices.at(static_cast<size_t>(selectedDeviceIdx_))->device->GetName())
                : "Select Device...";
        ImGui::SetNextItemWidth(180.0F * scale);
        if (ImGui::BeginCombo("##DevicePreset", previewText.c_str())) {
            for (size_t i = 0; i < validDevices.size(); ++i) {
                const bool isSelected = std::cmp_equal(selectedDeviceIdx_, i);
                if (ImGui::Selectable(validDevices.at(i)->device->GetName().c_str(), isSelected)) {
                    selectedDeviceIdx_ = static_cast<int>(i);
                    startAddr_ = validDevices.at(i)->startAddress;
                    endAddr_ = validDevices.at(i)->endAddress;
                }
                if (isSelected) {
                    ImGui::SetItemDefaultFocus();
                }
            }
            ImGui::EndCombo();
        }
    }

    ImGui::Spacing();

    ImGui::SetNextItemWidth(90.0F * scale);
    uint16_t startVal = startAddr_;
    if (ImGui::InputScalar("Start", ImGuiDataType_U16, &startVal, nullptr, nullptr, "0x%04X",
                           ImGuiInputTextFlags_CharsHexadecimal)) {
        startAddr_ = startVal;
        selectedDeviceIdx_ = -1;
    }

    ImGui::SameLine();
    ImGui::SetNextItemWidth(70.0F * scale);
    int sizeModeIdx = static_cast<int>(sizeMode_);
    if (ImGui::Combo("##SizeMode", &sizeModeIdx, "End\0Size\0")) {
        sizeMode_ = static_cast<RangeEndMode>(sizeModeIdx);
    }

    ImGui::SameLine();
    ImGui::SetNextItemWidth(90.0F * scale);
    if (sizeMode_ == RangeEndMode::EndAddress) {
        uint16_t endVal = endAddr_;
        if (ImGui::InputScalar("##EndAddr", ImGuiDataType_U16, &endVal, nullptr, nullptr, "0x%04X",
                               ImGuiInputTextFlags_CharsHexadecimal)) {
            endAddr_ = endVal;
            selectedDeviceIdx_ = -1;
        }
    } else {
        int length = (endAddr_ >= startAddr_) ? (endAddr_ - startAddr_ + 1) : 1;
        if (ImGui::DragInt("##Length", &length, 1.0F, 1, 0x10000, "%d B")) {
            length = std::clamp(length, 1, 0x10000);
            const int newEnd = static_cast<int>(startAddr_) + length - 1;
            endAddr_ = static_cast<uint16_t>(std::clamp(newEnd, 0, 0xFFFF));
            selectedDeviceIdx_ = -1;
        }
    }

    ImGui::SameLine();
    if (ImGui::SmallButton("+1B")) {
        if (endAddr_ < 0xFFFF) {
            endAddr_++;
            selectedDeviceIdx_ = -1;
        }
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("+16B")) {
        const int newEnd = static_cast<int>(endAddr_) + 16;
        endAddr_ = static_cast<uint16_t>(std::min(newEnd, 0xFFFF));
        selectedDeviceIdx_ = -1;
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("+256B")) {
        const int newEnd = static_cast<int>(endAddr_) + 256;
        endAddr_ = static_cast<uint16_t>(std::min(newEnd, 0xFFFF));
        selectedDeviceIdx_ = -1;
    }

    if (startAddr_ > endAddr_) {
        std::swap(startAddr_, endAddr_);
    }

    ImGui::SameLine();
    const int byteCount = endAddr_ - startAddr_ + 1;
    RenderTextDisabled(std::format("({} bytes)", byteCount));
}

void DataInspectorPanel::DrawAsciiStringsView(const Backend::IEmulatorBackend& backend,
                                              const Hardware::Bus& bus,
                                              float scale) {
    const int totalBytes = endAddr_ - startAddr_ + 1;

    if (ImGui::CollapsingHeader("Detected Strings in Range", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (ImGui::BeginChild("DetectedStringsChild", ImVec2(0, 110.0F * scale), ImGuiChildFlags_Borders)) {
            const uint64_t currentCycles = backend.GetTotalCycles();
            const bool rangeOrBackendChanged =
                (cachedBackend_ != &backend || cachedStartAddr_ != startAddr_ || cachedEndAddr_ != endAddr_);
            const bool isRunning = !backend.IsPaused() && !backend.IsHalted();
            const double now = ImGui::GetTime();
            constexpr double kStringsRefreshIntervalSec = 0.1;
            const bool dueForRefresh = rangeOrBackendChanged || !isRunning || lastStringsUpdateTime_ < 0.0 ||
                                       (now - lastStringsUpdateTime_) >= kStringsRefreshIntervalSec;
            if (rangeOrBackendChanged || (cachedCycles_ != currentCycles && dueForRefresh)) {
                cachedStrings_ = MemoryDataFormatter::DetectAsciiStrings(bus, startAddr_, endAddr_);
                cachedBackend_ = &backend;
                cachedStartAddr_ = startAddr_;
                cachedEndAddr_ = endAddr_;
                cachedCycles_ = currentCycles;
                lastStringsUpdateTime_ = now;
            }
            if (cachedStrings_.empty()) {
                RenderTextDisabled("No strings (>= 3 chars) found in selected range.");
            } else {
                ImGuiListClipper stringsClipper;
                stringsClipper.Begin(static_cast<int>(cachedStrings_.size()));
                while (stringsClipper.Step()) {
                    for (int i = stringsClipper.DisplayStart; i < stringsClipper.DisplayEnd; ++i) {
                        const auto& item = cachedStrings_[static_cast<size_t>(i)];
                        RenderText(std::format("0x{:04X} (+{}): \"{}\"", item.address, item.length, item.text));
                    }
                }
            }
        }
        ImGui::EndChild();
    }

    if (ImGui::BeginTable("AsciiByteTable", 4,
                          ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_ScrollY,
                          ImVec2(0, -1.0F))) {
        ImGui::TableSetupColumn("Offset", ImGuiTableColumnFlags_WidthFixed, 90.0F * scale);
        ImGui::TableSetupColumn("Address", ImGuiTableColumnFlags_WidthFixed, 100.0F * scale);
        ImGui::TableSetupColumn("Hex", ImGuiTableColumnFlags_WidthFixed, 70.0F * scale);
        ImGui::TableSetupColumn("ASCII Char", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();

        ImGuiListClipper clipper;
        clipper.Begin(totalBytes);
        while (clipper.Step()) {
            for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
                ImGui::TableNextRow();
                const auto addr = static_cast<Hardware::Word>(startAddr_ + i);
                const uint8_t byte = bus.ReadDirect(addr);

                ImGui::TableSetColumnIndex(0);
                RenderTextDisabled(std::format("+0x{:04X}", i));

                ImGui::TableSetColumnIndex(1);
                RenderText(std::format("0x{:04X}", addr));

                ImGui::TableSetColumnIndex(2);
                RenderText(std::format("{:02X}", byte));

                ImGui::TableSetColumnIndex(3);
                if (byte >= 32 && byte <= 126) {
                    RenderText(std::format("'{}'", static_cast<char>(byte)));
                } else if (byte == 0) {
                    RenderTextDisabled("\\0 (NULL)");
                } else {
                    RenderTextDisabled(std::format(". (0x{:02X})", byte));
                }
            }
        }
        ImGui::EndTable();
    }
}

void DataInspectorPanel::DrawPointersView(const Hardware::Bus& bus,
                                          std::span<const Hardware::DeviceRegistration> devices,
                                          float scale) {
    const int totalPointers = (endAddr_ - startAddr_ + 1) / 2;
    if (totalPointers <= 0) {
        RenderTextDisabled("Range must be at least 2 bytes to inspect 16-bit pointers.");
        return;
    }

    if (ImGui::BeginTable("PointersTable", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_ScrollY,
                          ImVec2(0, -1.0F))) {
        ImGui::TableSetupColumn("Address", ImGuiTableColumnFlags_WidthFixed, 90.0F * scale);
        ImGui::TableSetupColumn("Bytes [L H]", ImGuiTableColumnFlags_WidthFixed, 110.0F * scale);
        ImGui::TableSetupColumn("Target Pointer", ImGuiTableColumnFlags_WidthFixed, 120.0F * scale);
        ImGui::TableSetupColumn("Target Device", ImGuiTableColumnFlags_WidthFixed, 130.0F * scale);
        ImGui::TableSetupColumn("*Target Val", ImGuiTableColumnFlags_WidthFixed, 120.0F * scale);
        ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthFixed, 90.0F * scale);
        ImGui::TableHeadersRow();

        ImGuiListClipper clipper;
        clipper.Begin(totalPointers);
        while (clipper.Step()) {
            for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
                ImGui::PushID(i);
                ImGui::TableNextRow();
                const auto addr = static_cast<Hardware::Word>(startAddr_ + (i * 2));
                const uint16_t targetPtr = MemoryDataFormatter::ReadWordLE(bus, addr);
                const auto low = static_cast<uint8_t>(targetPtr & 0xFFU);
                const auto high = static_cast<uint8_t>(targetPtr >> 8U);

                ImGui::TableSetColumnIndex(0);
                RenderText(std::format("0x{:04X}", addr));

                ImGui::TableSetColumnIndex(1);
                RenderText(std::format("{:02X} {:02X}", low, high));

                ImGui::TableSetColumnIndex(2);
                RenderText(std::format("0x{:04X}", targetPtr));

                ImGui::TableSetColumnIndex(3);
                const Hardware::DeviceRegistration* hitDev = FindActiveBusDeviceAt(devices, targetPtr);
                if (hitDev != nullptr) {
                    DrawColoredText(Theme::GetDeviceColor(hitDev->device->GetName()), hitDev->device->GetName());
                } else {
                    RenderTextDisabled("Unmapped");
                }

                ImGui::TableSetColumnIndex(4);
                const uint8_t derefVal = bus.ReadDirect(targetPtr);
                const char derefChar = (derefVal >= 32 && derefVal <= 126) ? static_cast<char>(derefVal) : '.';
                RenderText(std::format("0x{:02X} ('{}')", derefVal, derefChar));

                ImGui::TableSetColumnIndex(5);
                if (ImGui::SmallButton("Inspect")) {
                    startAddr_ = targetPtr;
                    endAddr_ = static_cast<uint16_t>(std::min(static_cast<int>(targetPtr) + 31, 0xFFFF));
                    selectedDeviceIdx_ = -1;
                }

                ImGui::PopID();
            }
        }
        ImGui::EndTable();
    }
}

void DataInspectorPanel::DrawSignedIntegersView(const Backend::IEmulatorBackend& backend,
                                                const Hardware::Bus& bus,
                                                float scale) {
    int modeInt = static_cast<int>(intWidth_);
    if (ImGui::RadioButton("8-bit (int8_t)", &modeInt, static_cast<int>(DataWidth::Byte8))) {
        intWidth_ = DataWidth::Byte8;
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("16-bit Little-Endian (int16_t)", &modeInt, static_cast<int>(DataWidth::Word16))) {
        intWidth_ = DataWidth::Word16;
    }

    const bool isByte = (intWidth_ == DataWidth::Byte8);
    const int totalItems = isByte ? (endAddr_ - startAddr_ + 1) : ((endAddr_ - startAddr_ + 1) / 2);
    if (totalItems <= 0) {
        RenderTextDisabled("Not enough bytes in range for selected integer width.");
        return;
    }

    const uint64_t currentCycles = backend.GetTotalCycles();
    if (cachedArrayBackend_ != &backend || cachedArrayStart_ != startAddr_ || cachedArrayEnd_ != endAddr_ ||
        cachedArrayWidth_ != intWidth_ || cachedArrayCycles_ != currentCycles) {
        cachedArraySnippet_ = MemoryDataFormatter::FormatAsCArray(bus, startAddr_, endAddr_, intWidth_);
        cachedArrayBackend_ = &backend;
        cachedArrayStart_ = startAddr_;
        cachedArrayEnd_ = endAddr_;
        cachedArrayWidth_ = intWidth_;
        cachedArrayCycles_ = currentCycles;
    }

    RenderTextDisabled("Array preview:");
    ImGui::SameLine();
    RenderText(cachedArraySnippet_);
    ImGui::SameLine();
    if (ImGui::SmallButton("Copy")) {
        Frontend::Platform::SetClipboardText(cachedArraySnippet_);
    }

    if (ImGui::BeginTable("SignedIntTable", isByte ? 5 : 4,
                          ImGuiTableFlags_RowBg | ImGuiTableFlags_Borders | ImGuiTableFlags_ScrollY,
                          ImVec2(0, -1.0F))) {
        ImGui::TableSetupColumn("Index", ImGuiTableColumnFlags_WidthFixed, 80.0F * scale);
        ImGui::TableSetupColumn("Address", ImGuiTableColumnFlags_WidthFixed, 100.0F * scale);
        ImGui::TableSetupColumn("Signed (Dec)", ImGuiTableColumnFlags_WidthFixed, 120.0F * scale);
        ImGui::TableSetupColumn("Hex", ImGuiTableColumnFlags_WidthFixed, 100.0F * scale);
        if (isByte) {
            ImGui::TableSetupColumn("Unsigned (Dec)", ImGuiTableColumnFlags_WidthStretch);
        }
        ImGui::TableHeadersRow();

        ImGuiListClipper clipper;
        clipper.Begin(totalItems);
        while (clipper.Step()) {
            for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                RenderText(std::format("[{}]", i));

                if (isByte) {
                    const auto addr = static_cast<Hardware::Word>(startAddr_ + i);
                    const uint8_t raw = bus.ReadDirect(addr);
                    const auto sVal = static_cast<int8_t>(raw);

                    ImGui::TableSetColumnIndex(1);
                    RenderText(std::format("0x{:04X}", addr));

                    ImGui::TableSetColumnIndex(2);
                    RenderText(std::format("{}", static_cast<int>(sVal)));

                    ImGui::TableSetColumnIndex(3);
                    RenderText(std::format("0x{:02X}", raw));

                    ImGui::TableSetColumnIndex(4);
                    RenderText(std::format("{}", raw));
                } else {
                    const auto addr = static_cast<Hardware::Word>(startAddr_ + (i * 2));
                    const uint16_t raw = MemoryDataFormatter::ReadWordLE(bus, addr);
                    const auto sVal = static_cast<int16_t>(raw);

                    ImGui::TableSetColumnIndex(1);
                    RenderText(std::format("0x{:04X}", addr));

                    ImGui::TableSetColumnIndex(2);
                    RenderText(std::format("{}", static_cast<int>(sVal)));

                    ImGui::TableSetColumnIndex(3);
                    RenderText(std::format("0x{:04X}", raw));
                }
            }
        }
        ImGui::EndTable();
    }
}

void DataInspectorPanel::Draw(DebuggerContext& ctx) {
    if (!ctx.backend) {
        return;
    }
    const Hardware::Bus& bus = ctx.backend->GetMem();
    const auto& devices = bus.GetRegisteredDevices();

    ImGui::TextUnformatted("Data & Structure Inspector");
    ImGui::Separator();

    DrawRangeControls(devices, ctx.uiScale);
    ImGui::Spacing();

    if (ImGui::BeginTabBar("DataInspectorTabs")) {
        if (ImGui::BeginTabItem("ASCII Strings")) {
            DrawAsciiStringsView(*ctx.backend, bus, ctx.uiScale);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("16-bit Pointers")) {
            DrawPointersView(bus, devices, ctx.uiScale);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Signed Integers")) {
            DrawSignedIntegersView(*ctx.backend, bus, ctx.uiScale);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
}

}  // namespace GUI
