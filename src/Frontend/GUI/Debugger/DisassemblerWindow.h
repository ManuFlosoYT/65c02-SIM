#pragma once

#include <string_view>

#include "Frontend/GUI/Debugger/IDebuggerPanel.h"

namespace GUI {

class DisassemblerPanel final : public IDebuggerPanel {
public:
    [[nodiscard]] Control::DebuggerMode Mode() const noexcept override { return Control::DebuggerMode::Disassembly; }
    [[nodiscard]] std::string_view Title() const noexcept override { return "Disassembly"; }
    void Draw(DebuggerContext& ctx) override;

private:
    bool showHybrid_ = true;
};

}  // namespace GUI
