#pragma once

#include <string_view>

#include "Frontend/GUI/Debugger/IDebuggerPanel.h"

namespace GUI {

class MemoryScannerPanel final : public IDebuggerPanel {
public:
    [[nodiscard]] Control::DebuggerMode Mode() const noexcept override { return Control::DebuggerMode::MemoryScanner; }
    [[nodiscard]] std::string_view Title() const noexcept override { return "Memory Scanner"; }
    void Draw(DebuggerContext& ctx) override;
};

}  // namespace GUI
