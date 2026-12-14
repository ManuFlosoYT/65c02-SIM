#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "Frontend/GUI/Debugger/IDebuggerPanel.h"
#include "Frontend/GUI/Video/DebugTexture2D.h"
#include "Hardware/Core/Bus.h"

namespace GUI {

class MemoryLayoutPanel final : public IDebuggerPanel {
public:
    [[nodiscard]] Control::DebuggerMode Mode() const noexcept override { return Control::DebuggerMode::MemoryLayout; }
    [[nodiscard]] std::string_view Title() const noexcept override { return "Memory Layout"; }
    void OnBackendChanged(Backend::IEmulatorBackend* backend) override;
    void Draw(DebuggerContext& ctx) override;

private:
    void RebuildTexture();
    void DrawMappedDevicesTable(DebuggerContext& ctx);

    std::vector<Hardware::DeviceRegistration> editDevices_;
    std::vector<Hardware::DeviceRegistration> lastBusDevices_;
    bool layoutDirty_ = true;
    DebugTexture2D layoutTexture_;
    std::array<uint32_t, DebugTexture2D::kPixelCount> pixels_{};
    std::string collisionError_;
    bool showCollisionError_ = false;
};

}  // namespace GUI
