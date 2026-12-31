#include "Frontend/GUI/Debugger/MemoryLayoutWindow.h"

#include <imgui.h>

#include <algorithm>
#include <format>
#include <span>
#include <string>
#include <vector>

#include "Backend/IEmulatorBackend.h"
#include "Frontend/GUI/Debugger/DebuggerContext.h"
#include "Frontend/GUI/Debugger/MemoryDataFormatter.h"
#include "Frontend/GUI/Debugger/MemoryLayoutController.h"
#include "Frontend/GUI/Debugger/MemoryMapRasterizer.h"
#include "Frontend/GUI/PopupManager.h"
#include "Frontend/GUI/Style/Style.h"
#include "Frontend/Platform/PlatformCapabilities.h"

namespace GUI {

namespace {

void DrawMemoryLayoutTooltip(std::span<const Hardware::DeviceRegistration> devices, float imgSizeX, float imgSizeY) {
    const auto maybeAddr = ScreenPosToMemoryAddress(ImGui::GetMousePos(), ImGui::GetItemRectMin(), ImVec2(imgSizeX, imgSizeY));
    if (!maybeAddr) {
        return;
    }
    const Hardware::Word addr = *maybeAddr;

    if (ImGui::BeginItemTooltip()) {
        ImGui::TextUnformatted(std::format("Address: 0x{:04X}", addr).c_str());

        ForEachActiveBusDevice(devices, [addr](const Hardware::DeviceRegistration& reg) {
            if (addr >= reg.startAddress && addr <= reg.endAddress) {
                ImGui::PushStyleColor(ImGuiCol_Text, Theme::GetDeviceColor(reg.device->GetName()));
                ImGui::Text("- %s", reg.device->GetName().c_str());
                ImGui::PopStyleColor();
            }
        });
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
    std::vector<uint32_t> pixels(DebugTexture2D::kPixelCount);
    const std::span<uint32_t, DebugTexture2D::kPixelCount> pixelSpan(
        pixels.data(), DebugTexture2D::kPixelCount);
    MemoryMapRasterizer::BuildMapPixels(editDevices_, pixelSpan);
    layoutTexture_.Upload(pixelSpan);
}

void MemoryLayoutPanel::DrawMappedDevicesTable(DebuggerContext& ctx) {
    ImGui::TextUnformatted("Hardware Components");
    ImGui::Separator();

    const bool isCartridgeLoaded = ctx.backend->GetCartridge().loaded;
    if (isCartridgeLoaded) {
        ImGui::BeginDisabled(true);
    }

    if (ImGui::BeginTable("DeviceTable", 6, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("Name");
        ImGui::TableSetupColumn("Address", ImGuiTableColumnFlags_WidthFixed, 80.0F * ctx.uiScale);
        ImGui::TableSetupColumn("Size", ImGuiTableColumnFlags_WidthFixed, 80.0F * ctx.uiScale);
        ImGui::TableSetupColumn("Enabled", ImGuiTableColumnFlags_WidthFixed, 25.0F * ctx.uiScale);
        ImGui::TableSetupColumn("Ignored", ImGuiTableColumnFlags_WidthFixed, 25.0F * ctx.uiScale);
        ImGui::TableSetupColumn("Color", ImGuiTableColumnFlags_WidthFixed, 25.0F * ctx.uiScale);
        ImGui::TableHeadersRow();

        int devIdx = 0;
        const bool espSupported = Frontend::Platform::SupportsESP8266();
        for (auto& reg : editDevices_) {
            if (reg.isVirtual || reg.device == nullptr) {
                devIdx++;
                continue;
            }
            ImGui::PushID(devIdx);
            ImGui::TableNextRow();

            const bool isESP =
                MemoryLayoutController::ClassifyDevice(*ctx.backend, reg.device) == ManagedDeviceKind::ESP8266;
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
                reg.startAddress = static_cast<Hardware::Word>(base);
                reg.endAddress = static_cast<Hardware::Word>(base + size - 1);
                layoutDirty_ = true;
            }
            ImGui::PopItemWidth();

            ImGui::TableSetColumnIndex(2);
            int size = (reg.endAddress - reg.startAddress) + 1;
            ImGui::PushItemWidth(-FLT_MIN);
            if (ImGui::DragInt("##size", &size, 1.0F, 1, 0x10000, "0x%04X")) {
                const int maxSize = 0x10000 - static_cast<int>(reg.startAddress);
                size = std::clamp(size, 1, maxSize);
                reg.endAddress = static_cast<Hardware::Word>(reg.startAddress + size - 1);
                layoutDirty_ = true;
            }
            ImGui::PopItemWidth();

            ImGui::TableSetColumnIndex(3);
            if (ImGui::Checkbox("##en", &reg.enabled)) {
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
    if (!ctx.backend) {
        return;
    }

    Hardware::Bus& bus = ctx.backend->GetMem();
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
    mapSize = std::min(mapSize, ImGui::GetContentRegionAvail().y - 40.0F * ctx.uiScale);

    ImGui::Image(layoutTexture_.ImGuiTextureId(), ImVec2(mapSize, mapSize));

    if (ImGui::IsItemHovered()) {
        DrawMemoryLayoutTooltip(editDevices_, mapSize, mapSize);
    }

    ImGui::NextColumn();

    DrawMappedDevicesTable(ctx);

    ImGui::Spacing();
    ImGui::Separator();

    const bool isCartridgeLoaded = ctx.backend->GetCartridge().loaded;
    if (isCartridgeLoaded) {
        ImGui::BeginDisabled(true);
    }

    if (ImGui::Button("Apply & Reset Emulator", ImVec2(-1, 40.0F * ctx.uiScale))) {
        if (auto result = MemoryLayoutController::ApplyDeviceLayout(*ctx.backend, ctx.emulation, editDevices_); !result) {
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

    PopupManager::DrawCenteredModal("Collision Error",
                                    ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove,
                                    [this, uiScale = ctx.uiScale]() {
        ImGui::PushStyleColor(ImGuiCol_Text, Theme::Error);
        ImGui::TextUnformatted("Hardware Configuration Error:");
        ImGui::PopStyleColor();
        ImGui::PushTextWrapPos(0.0F);
        ImGui::TextUnformatted(collisionError_.c_str());
        ImGui::PopTextWrapPos();
        ImGui::Separator();
        if (ImGui::Button("OK", ImVec2(120.0F * uiScale, 0))) {
            ImGui::CloseCurrentPopup();
        }
    });

    ImGui::Columns(1);
}

}  // namespace GUI
