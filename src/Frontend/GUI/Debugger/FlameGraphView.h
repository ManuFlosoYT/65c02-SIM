#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Hardware/Core/SubroutineProfiler.h"

namespace Backend {
class IEmulatorBackend;
}  // namespace Backend

namespace GUI {

class FlameGraphView {
public:
    void Draw(Backend::IEmulatorBackend& backend,
              const Hardware::SubroutineProfiler::Snapshot& snapshot,
              float uiScale);

    bool DrawFilterControls(const char* inputId, const char* hint, float width, const char* clearLabel);

    [[nodiscard]] bool MatchesFilter(std::string_view name, uint16_t addr) const;
    [[nodiscard]] bool HasFilter() const noexcept { return filter_[0] != '\0'; }
    [[nodiscard]] std::string_view FilterText() const noexcept { return std::string_view(filter_.data()); }
    void ClearFilter() noexcept { filter_[0] = '\0'; }
    void ResetZoom() noexcept { zoomPath_.clear(); }

    [[nodiscard]] static std::string FormatHex16(uint16_t addr);

private:
    std::array<char, 128> filter_{};
    std::vector<std::pair<uint16_t, bool>> zoomPath_;
    bool rootAtTop_ = false;
};

}  // namespace GUI
