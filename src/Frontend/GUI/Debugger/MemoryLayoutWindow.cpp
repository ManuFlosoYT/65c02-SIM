#include "Frontend/GUI/Debugger/MemoryLayoutWindow.h"

#include <imgui.h>

#include <algorithm>
#include <format>
#include <span>
#include <string>
#include <vector>

#include "Backend/IEmulatorBackend.h"
#include "Frontend/Control/AppState.h"
#include "Frontend/GUI/Debugger/DebuggerContext.h"
#include "Frontend/GUI/Debugger/MemoryLayoutController.h"
#include "Frontend/GUI/Style/Style.h"
#include "Frontend/Platform/PlatformCapabilities.h"

using namespace Control;
using namespace Hardware;

namespace GUI {

namespace {

constexpr uint32_t PackRGBA(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) noexcept {
    return static_cast<uint32_t>(r) |
           (static_cast<uint32_t>(g) << 8U) |
           (static_cast<uint32_t>(b) << 16U) |
           (static_cast<uint32_t>(a) << 24U);
}

void DrawMemoryLayoutTooltip(std::span<const DeviceRegistration> devices, float imgSizeX, float imgSizeY) {
    const auto maybeAddr = ScreenPosToMemoryAddress(ImGui::GetMousePos(), ImGui::GetItemRectMin(), ImVec2(imgSizeX, imgSizeY));
    if (!maybeAddr) {
        return;
    }
    const Word addr = *maybeAddr;

    if (ImGui::BeginItemTooltip()) {
        ImGui::TextUnformatted(std::format("Address: 0x{:04X}", addr).c_str());

        for (const auto& reg : devices) {
            if (reg.enabled && !reg.isVirtual && addr >= reg.startAddress && addr <= reg.endAddress) {
                ImGui::PushStyleColor(ImGuiCol_Text, Theme::GetDeviceColor(reg.device->GetName()));
                ImGui::Text("- %s", reg.device->GetName().c_str());
                ImGui::PopStyleColor();
            }
        }
        ImGui::EndTooltip();
    }
}

}  // namespace

void MemoryLayoutPanel::OnBackendChanged(Backend::IEmulatorBackend* /*backend*/) {
    editDevices_.clear();
    lastBusDevices_.clear();
    layoutDirty_ = true;
    collisionError_.clear();
    showCollisionError_ = false;
}

void MemoryLayoutPanel::RebuildTexture() {
    pixels_.fill(PackRGBA(0, 0, 0));

    for (const auto& reg : editDevices_) {
        if (!reg.enabled || reg.isVirtual || reg.device == nullptr) {
            continue;
        }

        const ImVec4 color = Theme::GetDeviceColor(reg.device->GetName());
        const auto red = static_cast<uint8_t>(color.x * 255.0F);
        const auto green = static_cast<uint8_t>(color.y * 255.0F);
        const auto blue = static_cast<uint8_t>(color.z * 255.0F);

        for (int addr = reg.startAddress; addr <= static_cast<int>(reg.endAddress); ++addr) {
            const uint32_t existing = pixels_[static_cast<size_t>(addr)];
            if ((existing & 0x00FFFFFFU) != 0U) {
                const auto prevR = static_cast<uint8_t>(existing & 0xFFU);
                const auto prevG = static_cast<uint8_t>((existing >> 8U) & 0xFFU);
                const auto prevB = static_cast<uint8_t>((existing >> 16U) & 0xFFU);
                pixels_[static_cast<size_t>(addr)] = PackRGBA(
                    static_cast<uint8_t>((prevR + red) / 2U),
                    static_cast<uint8_t>((prevG + green) / 2U),
                    static_cast<uint8_t>((prevB + blue) / 2U));
            } else {
                pixels_[static_cast<size_t>(addr)] = PackRGBA(red, green, blue);
            }
        }
    }

    layoutTexture_.Upload(pixels_);
}

void MemoryLayoutPanel::DrawMappedDevicesTable(DebuggerContext& ctx) {
    AppState& state = ctx.state;
    ImGui::TextUnformatted("Hardware Components");
    ImGui::Separator();

    const bool isCartridgeLoaded = state.backend->GetCartridge().loaded;
    if (isCartridgeLoaded) {
        ImGui::BeginDisabled(true);
    }

    if (ImGui::BeginTable("DeviceTable", 6, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("Name");
        ImGui::TableSetupColumn("Address", ImGuiTableColumnFlags_WidthFixed, 80);
        ImGui::TableSetupColumn("Size", ImGuiTableColumnFlags_WidthFixed, 80);
        ImGui::TableSetupColumn("Enabled", ImGuiTableColumnFlags_WidthFixed, 25);
        ImGui::TableSetupColumn("Ignored", ImGuiTableColumnFlags_WidthFixed, 25);
        ImGui::TableSetupColumn("Color", ImGuiTableColumnFlags_WidthFixed, 25);
        ImGui::TableHeadersRow();

        int devIdx = 0;
        const bool espSupported = Frontend::Platform::SupportsESP8266();
        for (auto& reg : editDevices_) {
            if (reg.isVirtual) {
                devIdx++;
                continue;
            }
            ImGui::PushID(devIdx);
            ImGui::TableNextRow();

            const bool isESP =
                MemoryLayoutController::ClassifyDevice(*state.backend, reg.device) == ManagedDeviceKind::ESP8266;
            const bool disableESP = isESP && !espSupported;
            if (disableESP) {
                ImGui::BeginDisabled(true);
            }

            ImGui::TableSetColumnIndex(0);
            ImGui::TextUnformatted(reg.device->GetName().c_str());
            if (disableESP && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                ImGui::SetTooltip("The ESP8266 WiFi chip is only supported in native/local builds.");
            }

            ImGui::TableSetColumnIndex(1);
            int base = reg.startAddress;
            ImGui::PushItemWidth(-FLT_MIN);
            if (ImGui::DragInt("##base", &base, 1.0F, 0, 0xFFFF, "0x%04X")) {
                const int size = (reg.endAddress - reg.startAddress) + 1;
                base = std::clamp(base, 0, 0x10000 - size);
                reg.startAddress = static_cast<Word>(base);
                reg.endAddress = static_cast<Word>(base + size - 1);
                layoutDirty_ = true;
            }
            ImGui::PopItemWidth();

            ImGui::TableSetColumnIndex(2);
            int size = (reg.endAddress - reg.startAddress) + 1;
            ImGui::PushItemWidth(-FLT_MIN);
            if (ImGui::DragInt("##size", &size, 1.0F, 1, 0x10000, "0x%04X")) {
                const int maxSize = 0x10000 - static_cast<int>(reg.startAddress);
                size = std::clamp(size, 1, maxSize);
                reg.endAddress = static_cast<Word>(reg.startAddress + size - 1);
                layoutDirty_ = true;
            }
            ImGui::PopItemWidth();

            ImGui::TableSetColumnIndex(3);
            bool enabled = reg.enabled;
            if (ImGui::Checkbox("##en", &enabled)) {
                MemoryLayoutController::SetDeviceEnabled(state, reg, enabled);
                layoutDirty_ = true;
            }

            ImGui::TableSetColumnIndex(4);
            if (ImGui::Checkbox("##ign", &reg.ignoreCollision)) {
                layoutDirty_ = true;
            }

            ImGui::TableSetColumnIndex(5);
            ImGui::ColorButton("##device_color", Theme::GetDeviceColor(reg.device->GetName()), ImGuiColorEditFlags_NoTooltip);

            if (disableESP) {
                ImGui::EndDisabled();
            }

            ImGui::PopID();
            devIdx++;
        }
        ImGui::EndTable();
    }

    if (isCartridgeLoaded) {
        ImGui::EndDisabled();
    }
}

void MemoryLayoutPanel::Draw(DebuggerContext& ctx) {
    AppState& state = ctx.state;
    if (!state.backend) {
        return;
    }

    Bus& bus = state.backend->GetMem();
    if (lastBusDevices_ != bus.GetRegisteredDevices()) {
        lastBusDevices_ = bus.GetRegisteredDevices();
        editDevices_ = lastBusDevices_;
        layoutDirty_ = true;
    }

    if (layoutDirty_) {
        RebuildTexture();
        layoutDirty_ = false;
    }

    ImGui::Columns(2, "LayoutColumns", true);
    ImGui::SetColumnWidth(0, ImGui::GetWindowWidth() * 0.4F);

    ImGui::TextUnformatted("Memory Map Visualization");
    ImGui::Separator();
    float mapSize = ImGui::GetContentRegionAvail().x;
    mapSize = std::min(mapSize, ImGui::GetContentRegionAvail().y - 40.0F);

    ImGui::Image(layoutTexture_.ImGuiTextureId(), ImVec2(mapSize, mapSize));

    if (ImGui::IsItemHovered()) {
        DrawMemoryLayoutTooltip(editDevices_, mapSize, mapSize);
    }

    ImGui::NextColumn();

    DrawMappedDevicesTable(ctx);

    ImGui::Spacing();
    ImGui::Separator();

    const bool isCartridgeLoaded = state.backend->GetCartridge().loaded;
    if (isCartridgeLoaded) {
        ImGui::BeginDisabled(true);
    }

    if (ImGui::Button("Apply & Reset Emulator", ImVec2(-1, 40))) {
        if (auto result = MemoryLayoutController::ApplyDeviceLayout(*state.backend, editDevices_); !result) {
            collisionError_ = result.error();
            showCollisionError_ = true;
        } else {
            lastBusDevices_ = bus.GetRegisteredDevices();
        }
    }

    if (isCartridgeLoaded) {
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            if (ImGui::BeginTooltip()) {
                ImGui::TextUnformatted("Hardware mapping cannot be modified when a cartridge is loaded.");
                ImGui::EndTooltip();
            }
        }
    }

    if (showCollisionError_) {
        ImGui::OpenPopup("Collision Error");
        showCollisionError_ = false;
    }

    const ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5F, 0.5F));
    if (ImGui::BeginPopupModal("Collision Error", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0F, 0.0F, 0.0F, 1.0F));
        ImGui::TextUnformatted("Hardware Configuration Error:");
        ImGui::PopStyleColor();
        ImGui::PushTextWrapPos(0.0F);
        ImGui::TextUnformatted(collisionError_.c_str());
        ImGui::PopTextWrapPos();
        ImGui::Separator();
        if (ImGui::Button("OK", ImVec2(120, 0))) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    ImGui::Columns(1);
}

}  // namespace GUI
