#include "Frontend/GUI/Debugger/SubroutineAggregator.h"

#include <algorithm>
#include <array>
#include <format>
#include <span>
#include <unordered_map>
#include <utility>

#include "Hardware/Core/ByteUtils.h"

namespace GUI {

namespace {

void CollectMetrics(const std::shared_ptr<Hardware::FlameGraphNode>& node,
                    std::unordered_map<uint32_t, SubroutineMetric>& subMap,
                    size_t depth = 0) {
    if (!node || depth > 128) {
        return;
    }
    if (node->address != 0 || node->name != "Root") {
        const uint32_t key = (static_cast<uint32_t>(node->address) << 1U) | (node->isInterrupt ? 1U : 0U);
        auto& m = subMap[key];
        m.address = node->address;
        if (m.name.empty() || (m.name[0] == '$' && !node->name.empty() && node->name[0] != '$')) {
            m.name = node->name;
        }
        m.callCount += node->callCount;
        m.totalCycles += node->totalCycles;
        m.selfCycles += node->selfCycles;
        m.pageCrossPenalties += node->pageCrossPenalties;
        m.isInterrupt = node->isInterrupt;
    }
    for (const auto& child : node->children) {
        CollectMetrics(child, subMap, depth + 1);
    }
}

std::string LowercaseAscii(std::string_view input) {
    return Hardware::ByteUtils::ToLowerAscii(input);
}

}  // namespace

std::string FormatHex16(uint16_t addr) {
    return std::format("${:04X}", addr);
}

bool MatchesLoweredFilter(std::string_view name, uint16_t addr, std::string_view loweredFilter) noexcept {
    if (loweredFilter.empty()) {
        return true;
    }
    const auto matchesAt = [](std::string_view haystack, std::string_view needle) noexcept -> bool {
        if (needle.size() > haystack.size()) {
            return false;
        }
        const size_t limit = haystack.size() - needle.size();
        for (size_t i = 0; i <= limit; ++i) {
            bool ok = true;
            for (size_t j = 0; j < needle.size(); ++j) {
                if (Hardware::ByteUtils::ToLowerAscii(haystack[i + j]) != needle[j]) {
                    ok = false;
                    break;
                }
            }
            if (ok) {
                return true;
            }
        }
        return false;
    };

    if (matchesAt(name, loweredFilter)) {
        return true;
    }

    std::array<char, 8> hexBuf{};
    hexBuf[0] = '$';
    Hardware::ByteUtils::FormatHex4(addr, std::span<char, 4>(hexBuf.data() + 1, 4), false);
    const std::string_view hexDollar(hexBuf.data(), 5);
    return hexDollar.find(loweredFilter) != std::string_view::npos ||
           hexDollar.substr(1).find(loweredFilter) != std::string_view::npos;
}

bool MatchesSubroutineFilter(std::string_view name, uint16_t addr, std::string_view filter) {
    if (filter.empty()) {
        return true;
    }
    return MatchesLoweredFilter(name, addr, LowercaseAscii(filter));
}

std::vector<SubroutineMetric> SubroutineAggregator::Aggregate(
    const std::shared_ptr<Hardware::FlameGraphNode>& root,
    std::string_view filterText) {
    std::unordered_map<uint32_t, SubroutineMetric> subMap;
    CollectMetrics(root, subMap);

    const std::string loweredFilter = filterText.empty() ? std::string{} : LowercaseAscii(filterText);

    std::vector<SubroutineMetric> rows;
    rows.reserve(subMap.size());
    for (auto& [_, val] : subMap) {
        if (!loweredFilter.empty() && !MatchesLoweredFilter(val.name, val.address, loweredFilter)) {
            continue;
        }
        rows.push_back(std::move(val));
    }
    return rows;
}

}  // namespace GUI
