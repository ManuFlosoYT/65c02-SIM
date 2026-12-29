#pragma once

#include <imgui.h>

#include "Frontend/Control/EmulationState.h"

namespace Backend {
class IEmulatorBackend;
struct BackendErrorState;
}  // namespace Backend

namespace Control {
struct CRTParams;
struct EmulationState;
struct PopupState;
struct SDKState;
struct UpdateState;
class BackendLifecycleController;
class RomCartridgeController;
class StorageScriptController;
}  // namespace Control

namespace GUI::PopupManager {

struct ModalContext {
    Backend::IEmulatorBackend* backend = nullptr;
    Backend::BackendErrorState& backendError;
    Control::PopupState& popups;
    Control::UpdateState& update;
    Control::SDKState& sdk;
    Control::EmulationState& emulation;
    const Control::CRTParams& crt;
    Control::RomCartridgeController& romCartridge;
    Control::StorageScriptController& storage;
    Control::BackendLifecycleController& lifecycle;
    int cachedSidSampleRate = Control::kDefaultSidSampleRate;
    float uiScale = 1.0F;
    bool& requestExit;
};

inline void OpenModalIfIdle(const char* popupId, bool& triggerFlag) {
    if (triggerFlag && (!ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) || ImGui::IsPopupOpen(popupId))) {
        ImGui::OpenPopup(popupId);
        triggerFlag = false;
    }
}

template <typename BodyFn>
void DrawCenteredModal(const char* popupId, ImGuiWindowFlags flags, BodyFn&& body) {
    const ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Always, ImVec2(0.5F, 0.5F));
    if (ImGui::BeginPopupModal(popupId, nullptr, flags)) {
        body();
        ImGui::EndPopup();
    }
}

void DrawModals(ModalContext& ctx);

}  // namespace GUI::PopupManager
