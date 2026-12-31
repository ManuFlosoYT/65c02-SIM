#include "Frontend/GUI/SIDViewerWindow.h"

#include <imgui.h>

#include <array>

#include "Backend/IEmulatorBackend.h"
#include "Frontend/Control/EmulationState.h"
#include "Frontend/Control/GLRenderTargets.h"

namespace GUI {

void SIDViewerPanel::DrawContent(Backend::IEmulatorBackend* backend,
                                 const Control::EmulationState& emulation,
                                 bool shouldUpdate,
                                 float uiScale) {
    if (backend == nullptr) {
        return;
    }

    std::array<float, SIDAudioAnalyzer::NUM_BANDS> spectrum{};
    std::array<std::array<float, 3>, SIDAudioAnalyzer::NUM_BANDS> voiceShares{};
    bool fftComputed = false;
    auto ensureFFT = [&]() {
        if (!fftComputed) {
            audioAnalyzer_.ProcessFFT(backend->GetSID(), spectrum, voiceShares, shouldUpdate);
            fftComputed = true;
        }
    };

    bool trackerTabActive = false;
    if (ImGui::BeginTabBar("SIDViewerTabs")) {
        if (ImGui::BeginTabItem("Oscillators")) {
            ensureFFT();
            oscTab_.Draw(backend->GetSID(), audioAnalyzer_, sidTime_, shouldUpdate,
                         emulation.sidPhaseTrigger, emulation.sidADSRWarning, spectrum, voiceShares, uiScale);
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("FFT Spectrogram")) {
            ensureFFT();
            spectrumTab_.Draw(backend->GetSID(), spectrum, voiceShares, shouldUpdate, uiScale);
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Filter & Registers")) {
            trackerTabActive = true;
            filterTrackerTab_.Draw(backend->GetSID(), uiScale);
            ImGui::EndTabItem();
        }

        ImGui::EndTabBar();
    }
    backend->GetSID().SetTrackerLoggingEnabled(trackerTabActive);
}

void SIDViewerPanel::Draw(Backend::IEmulatorBackend* backend,
                          const Control::EmulationState& emulation,
                          Control::RenderState& render,
                          bool midiAudioActive,
                          const WindowSlot& slot) {
    ImGui::SetNextWindowPos(slot.pos, ImGuiCond_Always);
    ImGui::SetNextWindowSize(slot.size, ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
                        ImVec2(10.0F * render.uiScale, 2.0F * render.uiScale));
    ImGui::Begin("SID Viewer", nullptr, slot.flags | ImGuiWindowFlags_NoMove);

    render.sidWindowPos[0] = ImGui::GetWindowPos().x;
    render.sidWindowPos[1] = ImGui::GetWindowPos().y;
    render.sidWindowSize[0] = ImGui::GetWindowSize().x;
    render.sidWindowSize[1] = ImGui::GetWindowSize().y;

    const bool isRunningAndUnpaused = backend != nullptr && backend->IsRunning() && !backend->IsPaused();
    const bool shouldUpdate = isRunningAndUnpaused || midiAudioActive;
    if (shouldUpdate) {
        sidTime_ += ImGui::GetIO().DeltaTime;
    }

    DrawContent(backend, emulation, shouldUpdate, render.uiScale);

    ImGui::End();
    ImGui::PopStyleVar();
}

}  // namespace GUI
