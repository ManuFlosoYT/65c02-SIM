#pragma once

#include <array>
#include <string>

#include "Frontend/GUI/Debugger/IDebuggerPanel.h"
#include "Hardware/Audio/SIDFilter.h"

namespace GUI {

class SettingsPanel final : public IDebuggerPanel {
public:
    [[nodiscard]] Control::DebuggerMode Mode() const noexcept override { return Control::DebuggerMode::Settings; }
    [[nodiscard]] const char* Title() const noexcept override { return "Settings"; }
    void Draw(DebuggerContext& ctx) override;

private:
    void DrawEmulationSettings(DebuggerContext& ctx);
    void DrawScriptingSettings(DebuggerContext& ctx);
    void DrawSDCardSettings(DebuggerContext& ctx);
    void DrawSaveStateSettings(DebuggerContext& ctx);
    void DrawCRTSettingsPart1(DebuggerContext& ctx);
    void DrawCRTSettingsPart2(DebuggerContext& ctx);
    void DrawExportCartridgePopup(DebuggerContext& ctx);
    void ExportCartridgeToUrl(DebuggerContext& ctx, const std::string& manifestStr);

    std::array<char, 64> nameBuf_{"My Cartridge"};
    std::array<char, 64> authorBuf_{"Unknown"};
    std::array<char, 128> descBuf_{};
    std::array<char, 16> verBuf_{"1.1"};
    Hardware::SIDModel exportSidModel_ = Hardware::SIDModel::MOS8580;
};

}  // namespace GUI
