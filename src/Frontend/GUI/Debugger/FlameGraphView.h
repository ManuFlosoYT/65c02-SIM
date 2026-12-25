#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "Hardware/Core/SubroutineProfiler.h"

namespace GUI {

struct FlameGraphActions {
    bool clearData = false;
    std::optional<bool> setCaptureEnabled;
};

class FlameGraphView {
public:
    FlameGraphActions Draw(const Hardware::SubroutineProfiler::Snapshot& snapshot,
                           bool captureEnabled,
                           float uiScale);

    bool DrawFilterControls(const char* inputId, const char* hint, float width, const char* clearLabel);

    [[nodiscard]] bool HasFilter() const noexcept { return filter_[0] != '\0'; }
    [[nodiscard]] std::string_view FilterText() const noexcept { return std::string_view(filter_.data()); }
    void ClearFilter() noexcept { filter_[0] = '\0'; }
    void ResetZoom() noexcept { zoomPath_.clear(); }

private:
    struct RenderBox {
        std::shared_ptr<Hardware::FlameGraphNode> node;
        int depth = 0;
        int parentIdx = -1;
        double startFraction = 0.0;
        double widthFraction = 1.0;
    };

    std::array<char, 128> filter_{};
    std::vector<std::pair<uint16_t, bool>> zoomPath_;
    std::vector<RenderBox> boxes_;
    bool rootAtTop_ = false;
};

}  // namespace GUI
