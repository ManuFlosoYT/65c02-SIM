#include "Hardware/Core/PageCrossTracker.h"

namespace Hardware {

void PageCrossTracker::OnPageCross(uint16_t pc, uint16_t baseAddr, uint16_t effectiveAddr,
                                   uint16_t subroutineAddr, std::string_view subroutineName) {
    const uint64_t key = (static_cast<uint64_t>(pc) << 32) |
                         (static_cast<uint64_t>(baseAddr) << 16) |
                         static_cast<uint64_t>(effectiveAddr);
    if (auto it = alertIndexByKey.find(key); it != alertIndexByKey.end()) {
        alerts[it->second].count++;
        return;
    }

    alertIndexByKey.emplace(key, alerts.size());
    PageCrossAlert alert;
    alert.pc = pc;
    alert.baseAddr = baseAddr;
    alert.effectiveAddr = effectiveAddr;
    alert.subroutineAddr = subroutineAddr;
    alert.subroutineName = std::string(subroutineName);
    alert.count = 1;
    alerts.push_back(std::move(alert));
}

void PageCrossTracker::ClearAlerts() {
    alerts.clear();
    alertIndexByKey.clear();
}

uint32_t PageCrossTracker::GetTotalPenalties() const {
    uint32_t total = 0;
    for (const auto& alert : alerts) {
        total += alert.count;
    }
    return total;
}

}  // namespace Hardware
