#include "Frontend/GUI/Debugger/SymbolPickerWidget.h"

#include <imgui.h>

#include "Frontend/Control/SymbolLoaderService.h"
#include "Frontend/Platform/PlatformCapabilities.h"
#include "Frontend/Platform/PlatformFileTransfer.h"

namespace GUI {

void SymbolPickerWidget::DrawLoadButton(const char* dialogKey,
                                        Control::ROMState& rom,
                                        Backend::IEmulatorBackend* backend) {
    const bool symbolsSupported = Frontend::Platform::SupportsDebugSymbols();
    ImGui::BeginDisabled(!symbolsSupported);
    if (ImGui::Button("Load Symbols (.dbg / .elf)")) {
        Frontend::Platform::OpenFile(
            {
                .key = dialogKey,
                .title = "Load Debug Symbols",
                .nativeFilters = ".dbg,.elf",
                .webAccept = ".dbg,.elf",
            },
            [&rom, backend](const Frontend::Platform::PickedFile& picked) {
                if (picked.isInMemory) {
                    Control::SymbolLoaderService::LoadFromMemory(rom, backend, picked.pathOrName, picked.bytes);
                } else {
                    Control::SymbolLoaderService::LoadFromFile(rom, backend, picked.pathOrName);
                }
            });
    }
    ImGui::EndDisabled();
    if (!symbolsSupported && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::SetTooltip("Debug symbols are not supported in the web build.");
    }
}

}  // namespace GUI
