#pragma once

#include "Frontend/GUI/Debugger/IDebuggerPanel.h"

namespace GUI {

class DisassemblerPanel final : public IDebuggerPanel {
public:
    [[nodiscard]] Control::DebuggerMode Mode() const noexcept override { return Control::DebuggerMode::Disassembly; }
    [[nodiscard]] const char* Title() const noexcept override { return "Disassembly"; }
    void Draw(DebuggerContext& ctx) override;

private:
    bool showHybrid_ = true;
};

}  // namespace GUI
