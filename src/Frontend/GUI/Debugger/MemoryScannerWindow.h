#pragma once

#include "Frontend/GUI/Debugger/IDebuggerPanel.h"
#include "Hardware/Core/MemoryScanner.h"

namespace GUI {

class MemoryScannerPanel final : public IDebuggerPanel {
public:
    [[nodiscard]] Control::DebuggerMode Mode() const noexcept override { return Control::DebuggerMode::MemoryScanner; }
    [[nodiscard]] const char* Title() const noexcept override { return "Memory Scanner"; }
    void OnBackendChanged(Backend::IEmulatorBackend* backend) override;
    void Reset() override;
    void Draw(DebuggerContext& ctx) override;

private:
    Control::ScannerState scanner_;
};

}  // namespace GUI
