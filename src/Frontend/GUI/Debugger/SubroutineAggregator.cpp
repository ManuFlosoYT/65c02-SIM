#include "Frontend/GUI/Debugger/SubroutineAggregator.h"

#include <cctype>
#include <format>
#include <unordered_map>
#include <utility>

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
    std::string out(input);
    for (char& c : out) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

bool MatchesLoweredFilter(std::string_view name, uint16_t addr, std::string_view loweredFilter) {
    const std::string n = LowercaseAscii(name);
    if (n.find(loweredFilter) != std::string::npos) {
        return true;
    }

    const std::string hexPlain = std::format("{:04x}", addr);
    if (hexPlain.find(loweredFilter) != std::string::npos) {
        return true;
    }
    const std::string hexDollar = std::format("${:04x}", addr);
    return hexDollar.find(loweredFilter) != std::string::npos;
}

}  // namespace

std::string FormatHex16(uint16_t addr) {
    return std::format("${:04X}", addr);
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
