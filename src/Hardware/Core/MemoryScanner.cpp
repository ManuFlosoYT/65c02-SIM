#include "Hardware/Core/MemoryScanner.h"
#include "Hardware/Core/Bus.h"

#include <algorithm>
#include <string_view>

namespace Control {

namespace {

std::size_t ScanSize(const ScanQuery& query) {
    switch (query.type) {
        case ScanType::U8:
            return 1;
        case ScanType::U16:
            return 2;
        default:
            return query.text.size();
    }
}

std::uint16_t ReadNumber(ScanType type, std::uint16_t addr, const ReadFn& read) {
    auto low = static_cast<std::uint16_t>(read(addr));
    if (type == ScanType::U8) {
        return low;
    }
    return static_cast<std::uint16_t>(low | (read(static_cast<std::uint16_t>(addr + 1)) << 8U));
}

bool MatchesText(std::string_view text, std::uint16_t addr, const ReadFn& read) {
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (read(static_cast<std::uint16_t>(addr + i)) != static_cast<std::uint8_t>(text[i])) {
            return false;
        }
    }
    return true;
}

}  // namespace

std::vector<ScanCandidate> FirstScan(const ScanQuery& query, std::uint16_t start, std::uint16_t end, bool unknown,
                                     const ReadFn& read) {
    std::vector<ScanCandidate> result;
    const std::size_t size = ScanSize(query);
    if (size == 0 || start > end || static_cast<std::size_t>(end - start) + 1 < size) {
        return result;
    }
    const std::size_t totalAddresses = static_cast<std::size_t>(end - start) - size + 2;
    if (unknown && query.type != ScanType::String) {
        result.reserve(totalAddresses);
    } else {
        result.reserve(std::min<std::size_t>(totalAddresses, 256));
    }
    for (std::size_t addr = start; addr + size - 1 <= end; ++addr) {
        auto address = static_cast<std::uint16_t>(addr);
        if (query.type == ScanType::String) {
            if (MatchesText(query.text, address, read)) {
                result.push_back({address, 0});
            }
            continue;
        }
        std::uint16_t current = ReadNumber(query.type, address, read);
        if (unknown || current == query.value) {
            result.push_back({address, current});
        }
    }
    return result;
}

void NextScan(std::vector<ScanCandidate>& candidates, const ScanQuery& query, const ReadFn& read) {
    auto keep = [&](ScanCandidate& cand) {
        if (query.type == ScanType::String) {
            return MatchesText(query.text, cand.address, read);
        }
        std::uint16_t current = ReadNumber(query.type, cand.address, read);
        std::uint16_t before = cand.previous;
        cand.previous = current;
        switch (query.filter) {
            case ScanFilter::Exact:
                return current == query.value;
            case ScanFilter::Increased:
                return current > before;
            case ScanFilter::Decreased:
                return current < before;
            default:
                return current == before;
        }
    };
    std::erase_if(candidates, [&](ScanCandidate& cand) { return !keep(cand); });
}

void ClearScan(ScannerState& state) {
    state.Clear();
}

std::string ReadText(const ReadFn& read, std::uint16_t addr, std::size_t length) {
    std::string out;
    out.reserve(length);
    for (std::size_t i = 0; i < length; ++i) {
        auto byte = read(static_cast<std::uint16_t>(addr + i));
        out += (byte >= 32 && byte <= 126) ? static_cast<char>(byte) : '.';
    }
    return out;
}

std::string ReadText(Hardware::Bus& bus, std::uint16_t addr, std::size_t length) {
    return ReadText([&bus](std::uint16_t a) { return bus.ReadDirect(a); }, addr, length);
}

}  // namespace Control

