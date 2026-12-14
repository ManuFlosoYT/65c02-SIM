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

}  // namespace

std::string FormatHex16(uint16_t addr) {
    return std::format("${:04X}", addr);
}

bool MatchesSubroutineFilter(std::string_view name, uint16_t addr, std::string_view filter) {
    if (filter.empty()) {
        return true;
    }
    std::string f(filter);
    for (char& c : f) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }

    std::string n(name);
    for (char& c : n) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    if (n.find(f) != std::string::npos) {
        return true;
    }

    const std::string hexPlain = std::format("{:04x}", addr);
    if (hexPlain.find(f) != std::string::npos) {
        return true;
    }
    const std::string hexDollar = std::format("${:04x}", addr);
    return hexDollar.find(f) != std::string::npos;
}

std::vector<SubroutineMetric> SubroutineAggregator::Aggregate(
    const std::shared_ptr<Hardware::FlameGraphNode>& root,
    std::string_view filterText) {
    std::unordered_map<uint32_t, SubroutineMetric> subMap;
    CollectMetrics(root, subMap);

    std::vector<SubroutineMetric> rows;
    rows.reserve(subMap.size());
    for (auto& [_, val] : subMap) {
        if (!filterText.empty() && !MatchesSubroutineFilter(val.name, val.address, filterText)) {
            continue;
        }
        rows.push_back(std::move(val));
    }
    return rows;
}

}  // namespace GUI
