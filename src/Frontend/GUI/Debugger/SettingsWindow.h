#pragma once

#include <array>
#include <string>
#include <string_view>

#include "Frontend/GUI/Debugger/IDebuggerPanel.h"

namespace Control {
class SettingsController;
}  // namespace Control

namespace GUI {

class SettingsPanel final : public IDebuggerPanel {
public:
    [[nodiscard]] Control::DebuggerMode Mode() const noexcept override { return Control::DebuggerMode::Settings; }
    [[nodiscard]] std::string_view Title() const noexcept override { return "Settings"; }
    void Draw(DebuggerContext& ctx) override;

private:
    void DrawEmulationSettings(DebuggerContext& ctx);
    void DrawScriptingSettings(DebuggerContext& ctx);
    void DrawSDCardSettings(DebuggerContext& ctx);
    void DrawSaveStateSettings(DebuggerContext& ctx);
    void DrawCRTSettingsPart1(DebuggerContext& ctx);
    void DrawCRTSettingsPart2(DebuggerContext& ctx);
    void DrawExportCartridgePopup(DebuggerContext& ctx);
    void ExportCartridgeToUrl(const Control::SettingsController& settings, const std::string& manifestStr);

    std::array<char, 64> nameBuf_{"My Cartridge"};
    std::array<char, 64> authorBuf_{"Unknown"};
    std::array<char, 128> descBuf_{};
    std::array<char, 16> verBuf_{"1.1"};
    int exportSidModel_ = 1;  // 0=6581, 1=8580
};

}  // namespace GUI
