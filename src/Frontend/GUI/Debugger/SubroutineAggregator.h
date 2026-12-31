#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "Hardware/Core/SubroutineProfiler.h"

namespace GUI {

struct SubroutineMetric {
    uint16_t address = 0;
    std::string name;
    uint32_t callCount = 0;
    uint64_t totalCycles = 0;
    uint64_t selfCycles = 0;
    uint32_t pageCrossPenalties = 0;
    bool isInterrupt = false;
};

[[nodiscard]] std::string FormatHex16(uint16_t addr);
[[nodiscard]] bool MatchesLoweredFilter(std::string_view name, uint16_t addr, std::string_view loweredFilter) noexcept;
[[nodiscard]] bool MatchesSubroutineFilter(std::string_view name, uint16_t addr, std::string_view filter);

class SubroutineAggregator {
public:
    [[nodiscard]] static std::vector<SubroutineMetric> Aggregate(
        const std::shared_ptr<Hardware::FlameGraphNode>& root,
        std::string_view filterText);
};

}  // namespace GUI
